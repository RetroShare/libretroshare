/*******************************************************************************
 * libretroshare/src/services: p3posted.cc                                     *
 *                                                                             *
 * libretroshare: retroshare core library                                      *
 *                                                                             *
 * Copyright 2012-2013 Robert Fernie <retroshare@lunamutt.com>                 *
 *                                                                             *
 * This program is free software: you can redistribute it and/or modify        *
 * it under the terms of the GNU Lesser General Public License as              *
 * published by the Free Software Foundation, either version 3 of the          *
 * License, or (at your option) any later version.                             *
 *                                                                             *
 * This program is distributed in the hope that it will be useful,             *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of              *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the                *
 * GNU Lesser General Public License for more details.                         *
 *                                                                             *
 * You should have received a copy of the GNU Lesser General Public License    *
 * along with this program. If not, see <https://www.gnu.org/licenses/>.       *
 *                                                                             *
 *******************************************************************************/
#include "services/p3posted.h"
#include "retroshare/rsgxscircles.h"
#include "retroshare/rspeers.h"
#include "rsitems/rsposteditems.h"

#include <math.h>
#include <functional>
#include <typeinfo>


/****
 * #define POSTED_DEBUG 1
 ****/

/*extern*/ RsPosted* rsPosted = nullptr;

/********************************************************************************/
/******************* Startup / Tick    ******************************************/
/********************************************************************************/

p3Posted::p3Posted(
        RsGeneralDataService *gds, RsNetworkExchangeService *nes,
        RsGixs* gixs ) :
    p3PostBase( gds, nes, gixs, new RsGxsPostedSerialiser(), RS_SERVICE_GXS_TYPE_POSTED ),
    RsPosted(static_cast<RsGxsIface&>(*this)) {}

const std::string GXS_POSTED_APP_NAME = "gxsposted";
const uint16_t GXS_POSTED_APP_MAJOR_VERSION  =       1;
const uint16_t GXS_POSTED_APP_MINOR_VERSION  =       0;
const uint16_t GXS_POSTED_MIN_MAJOR_VERSION  =       1;
const uint16_t GXS_POSTED_MIN_MINOR_VERSION  =       0;

static const uint32_t GXS_POSTED_CONFIG_MAX_TIME_NOTIFY_STORAGE = 86400*30*2 ; // ignore notifications for 2 months
static const uint8_t  GXS_POSTED_CONFIG_SUBTYPE_NOTIFY_RECORD   = 0x01 ;

RsServiceInfo p3Posted::getServiceInfo()
{
        return RsServiceInfo(RS_SERVICE_GXS_TYPE_POSTED,
                GXS_POSTED_APP_NAME,
                GXS_POSTED_APP_MAJOR_VERSION,
                GXS_POSTED_APP_MINOR_VERSION,
                GXS_POSTED_MIN_MAJOR_VERSION,
                GXS_POSTED_MIN_MINOR_VERSION);
}

bool p3Posted::groupShareKeys(const RsGxsGroupId& groupId,const std::set<RsPeerId>& peers)
{
        RsGenExchange::shareGroupPublishKey(groupId,peers) ;
        return true ;
}

bool p3Posted::getGroupData(const uint32_t &token, std::vector<RsPostedGroup> &groups)
{
	std::vector<RsGxsGrpItem*> grpData;
	bool ok = RsGenExchange::getGroupData(token, grpData);
		
	if(ok)
	{
		std::vector<RsGxsGrpItem*>::iterator vit = grpData.begin();
		
		for(; vit != grpData.end(); ++vit)
		{
			RsGxsPostedGroupItem* item = dynamic_cast<RsGxsPostedGroupItem*>(*vit);
			if (item)
			{
				RsPostedGroup grp;
				item->toPostedGroup(grp, true);
				delete item;
				groups.push_back(grp);
			}
			else
			{
				std::cerr << "Not a RsGxsPostedGroupItem, deleting!" << std::endl;
				delete *vit;
			}
		}
	}
	return ok;
}

template<class T> static void sortPostMetas(
        std::vector<T>& posts,
        const std::function< RsMsgMetaData& (T&) >& get_meta,
        std::map<RsGxsMessageId,
                 std::pair<uint32_t, std::set<RsGxsMessageId> > >& original_versions )
{
    std::map<RsGxsMessageId,uint32_t> search_map;
    for(uint32_t i = 0; i < posts.size(); ++i)
        search_map[get_meta(posts[i]).mMsgId] = i;

    for(uint32_t i = 0; i < posts.size(); ++i)
    {
        std::function<RsGxsMessageId (
                uint32_t, std::set<RsGxsMessageId>&,
                rstime_t, uint32_t, int)> recurs_find_top_level =
        [&posts,&search_map,&recurs_find_top_level,&original_versions,&get_meta]
        ( uint32_t index, std::set<RsGxsMessageId>& collected_versions,
          rstime_t newest_time, uint32_t newest_index, int /*depth*/ )
        -> RsGxsMessageId
        {
            const auto& m(get_meta(posts[index]));

            if(m.mPublishTs > newest_time)
            {
                newest_index = index;
                newest_time  = m.mPublishTs;
            }
            collected_versions.insert(m.mMsgId);

            RsGxsMessageId top_level_id;
            std::map<RsGxsMessageId,uint32_t>::const_iterator it;

            if(m.mOrigMsgId.isNull() || m.mOrigMsgId == m.mMsgId)
            {
                top_level_id = m.mMsgId;
            }
            else if((it = search_map.find(m.mOrigMsgId)) == search_map.end())
            {
                // Parent not in our set: still treat the known root as the
                // chain origin so that a later version referring to a
                // deleted parent still gets grouped correctly.
                top_level_id = m.mOrigMsgId;
                collected_versions.insert(m.mOrigMsgId);
            }
            else
            {
                top_level_id = recurs_find_top_level(
                            it->second, collected_versions,
                            newest_time, newest_index, 0);
                // Cache: avoid re-walking this node if it is met again.
                get_meta(posts[index]).mOrigMsgId = top_level_id;
                return top_level_id;
            }

            auto vit = original_versions.find(top_level_id);
            if(vit != original_versions.end())
            {
                if(get_meta(posts[vit->second.first]).mPublishTs < newest_time)
                    vit->second.first = newest_index;
            }
            else
            {
                original_versions[top_level_id].first = newest_index;
            }
            original_versions[top_level_id].second.insert(
                        collected_versions.begin(), collected_versions.end());

            return top_level_id;
        };

        std::set<RsGxsMessageId> versions_set;
        recurs_find_top_level(i, versions_set,
                              get_meta(posts[i]).mPublishTs, i, 0);
    }
}

void p3Posted::sortPosts(std::vector<RsPostedPost>& posts,
                         const std::vector<RsGxsComment>& comments,
                         const std::vector<RsGxsVote>& votes) const
{
    if(posts.empty()) return;

    // ---- 1. Group by version chain ----
    std::function< RsMsgMetaData& (RsPostedPost&) > get_meta =
            [](RsPostedPost& p) -> RsMsgMetaData& { return p.mMeta; };
    std::map<RsGxsMessageId,
             std::pair<uint32_t, std::set<RsGxsMessageId> > > original_versions;
    sortPostMetas(posts, get_meta, original_versions);

    // ---- 2. Compute per-version stats from the votes/comments vectors ----
    std::map<RsGxsMessageId,uint32_t> post_indices;
    for(uint32_t i = 0; i < posts.size(); ++i)
    {
        post_indices[posts[i].mMeta.mMsgId] = i;
        posts[i].mUpVotes   = 0;
        posts[i].mDownVotes = 0;
        posts[i].mComments  = 0;
    }
    for(const auto& c : comments)
    {
        auto it = post_indices.find(c.mMeta.mThreadId);
        if(it != post_indices.end())
            ++posts[it->second].mComments;
    }
    for(const auto& v : votes)
    {
        auto it = post_indices.find(v.mMeta.mThreadId);
        if(it == post_indices.end()) continue;
        if(v.mVoteType == GXS_VOTE_UP)
            ++posts[it->second].mUpVotes;
        else if(v.mVoteType == GXS_VOTE_DOWN)
            ++posts[it->second].mDownVotes;
    }

    // ---- 3. Roll older versions' stats into the newest version, then
    //         keep only the newest version of each chain ----
    std::map<uint32_t,RsGxsMessageId> ids;
    for(const auto& ov : original_versions)
        ids[ov.second.first] = ov.first;   // index-of-newest -> chain root

    std::vector<RsPostedPost> mPosts;
    mPosts.reserve(ids.size());
    for(const auto& id_pair : ids)
    {
        mPosts.push_back(std::move(posts[id_pair.first]));
        auto& latest = mPosts.back();
        latest.mOlderVersions = original_versions[id_pair.second].second;

        // Aggregate vote / comment stats across the whole chain.
        for(const auto& o_version : latest.mOlderVersions)
        {
            if(o_version == latest.mMeta.mMsgId) continue;  // skip self
            auto oit = post_indices.find(o_version);
            if(oit == post_indices.end()) continue;         // pruned / missing
            
            const RsPostedPost& older = posts[oit->second];
            latest.mUpVotes   += older.mUpVotes;
            latest.mDownVotes += older.mDownVotes;
            latest.mComments  += older.mComments;

            // [FIX] Propagate vote status from older versions to the latest version.
            // Without this, an edit would reset the user's vote status to "unvoted",
            // allowing them to vote again on the same logical thread.
            if (older.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_VOTE_MASK) {
                latest.mMeta.mMsgStatus |= (older.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_VOTE_MASK);
            }
        }
    }
    posts = std::move(mPosts);
}


bool p3Posted::getPostData(
        const uint32_t &token, std::vector<RsPostedPost> &msgs,
        std::vector<RsGxsComment> &cmts,
        std::vector<RsGxsVote> &vots)
{
#ifdef POSTED_DEBUG
	RsDbg() << __PRETTY_FUNCTION__ << std::endl;
#endif

	GxsMsgDataMap msgData;
	rstime_t now = time(NULL);
	if(!RsGenExchange::getMsgData(token, msgData))
	{
		RsErr() << __PRETTY_FUNCTION__ << " ERROR in request" << std::endl;
		return false;
	}

	GxsMsgDataMap::iterator mit = msgData.begin();

	for(; mit != msgData.end(); ++mit)
	{
		std::vector<RsGxsMsgItem*>& msgItems = mit->second;
		std::vector<RsGxsMsgItem*>::iterator vit = msgItems.begin();

		for(; vit != msgItems.end(); ++vit)
		{
			RsGxsPostedPostItem* postItem =
			        dynamic_cast<RsGxsPostedPostItem*>(*vit);

			if(postItem)
			{
				// TODO Really needed all of these lines?
				RsPostedPost msg = postItem->mPost;
				msg.mMeta = postItem->meta;
				postItem->toPostedPost(msg, true);

				msgs.push_back(msg);
				delete postItem;
			}
			else
			{
				RsGxsCommentItem* cmtItem =
				        dynamic_cast<RsGxsCommentItem*>(*vit);
				if(cmtItem)
				{
					RsGxsComment cmt;
					RsGxsMsgItem *mi = (*vit);
					cmt = cmtItem->mMsg;
					cmt.mMeta = mi->meta;
#ifdef GXSCOMMENT_DEBUG
					RsDbg() << __PRETTY_FUNCTION__ << " Found Comment:" << std::endl;
					cmt.print(std::cerr,"  ", "cmt");
#endif
					cmts.push_back(cmt);
					delete cmtItem;
				}
				else
				{
					RsGxsVoteItem* votItem =
					        dynamic_cast<RsGxsVoteItem*>(*vit);
					if(votItem)
					{
						RsGxsVote vot;
						RsGxsMsgItem *mi = (*vit);
						vot = votItem->mMsg;
						vot.mMeta = mi->meta;
						vots.push_back(vot);
						delete votItem;
					}
					else
					{
						RsGxsMsgItem* msg = (*vit);
						//const uint16_t RS_SERVICE_GXS_TYPE_CHANNELS    = 0x0217;
						//const uint8_t RS_PKT_SUBTYPE_GXSCHANNEL_POST_ITEM = 0x03;
						//const uint8_t RS_PKT_SUBTYPE_GXSCOMMENT_COMMENT_ITEM = 0xf1;
						//const uint8_t RS_PKT_SUBTYPE_GXSCOMMENT_VOTE_ITEM = 0xf2;
						RsErr() << __PRETTY_FUNCTION__
						        << "Not a PostedPostItem neither a "
						        << "RsGxsCommentItem neither a RsGxsVoteItem"
						        << " PacketService=" << std::hex << (int)msg->PacketService() << std::dec
						        << " PacketSubType=" << std::hex << (int)msg->PacketSubType() << std::dec
						        << " type name    =" << typeid(*msg).name()
						        << " , deleting!" << std::endl;
						delete *vit;
					}
				}
			}
		}
	}
       // Aggregate version chains and their stats before calculating scores
       sortPosts(msgs, cmts, vots);
 
       // Now calculate scores on the retained (latest) versions with aggregated stats
       for(auto& msg : msgs)
               msg.calculateScores(now);
	return true;
}

bool p3Posted::getPostData(
        const uint32_t &token, std::vector<RsPostedPost> &posts, std::vector<RsGxsComment> &cmts)
{
	std::vector<RsGxsVote> vots;
	return getPostData( token, posts, cmts, vots);
}

bool p3Posted::getPostData(
        const uint32_t &token, std::vector<RsPostedPost> &posts)
{
	std::vector<RsGxsComment> cmts;
	std::vector<RsGxsVote> vots;
	return getPostData( token, posts, cmts, vots);
}

//Not currently used
/*bool p3Posted::getRelatedPosts(const uint32_t &token, std::vector<RsPostedPost> &msgs)
{
	GxsMsgRelatedDataMap msgData;
	bool ok = RsGenExchange::getMsgRelatedData(token, msgData);
	rstime_t now = time(NULL);
			
	if(ok)
	{
		GxsMsgRelatedDataMap::iterator mit = msgData.begin();
		
		for(; mit != msgData.end(); ++mit)
		{
			std::vector<RsGxsMsgItem*>& msgItems = mit->second;
			std::vector<RsGxsMsgItem*>::iterator vit = msgItems.begin();
			
			for(; vit != msgItems.end(); ++vit)
			{
				RsGxsPostedPostItem* item = dynamic_cast<RsGxsPostedPostItem*>(*vit);
		
				if(item)
				{
					RsPostedPost msg = item->mPost;
					msg.mMeta = item->meta;
					msg.calculateScores(now);

					msgs.push_back(msg);
					delete item;
				}
				else
				{
					std::cerr << "Not a PostedPostItem, deleting!" << std::endl;
					delete *vit;
				}
			}
		}
	}
			
	return ok;
}*/


/********************************************************************************************/
/********************************************************************************************/
/********************************************************************************************/

/* Switched from having explicit Ranking calculations to calculating the set of scores
 * on each RsPostedPost item.
 *
 * TODO: move this function to be part of RsPostedPost - then the GUI 
 * can reuse is as necessary.
 *
 */

 bool RsPostedPost::calculateScores(rstime_t ref_time)
 {
    /* so we want to calculate all the scores for this Post. */
    PostStats stats;
    extractPostCache(mMeta.mServiceString, stats);
    
    mUpVotes   = stats.up_votes;
    mDownVotes = stats.down_votes;
    mComments  = stats.comments;
    
    mHaveVoted = (mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_VOTE_MASK);
    
    // [FIX] Populate specific vote direction flags for UI accuracy
    mIsUpVoted   = (mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_VOTE_UP);
    mIsDownVoted = (mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_VOTE_DOWN);

    rstime_t age_secs = ref_time - mMeta.mPublishTs;
 

 #define POSTED_AGESHIFT (2.0)
 #define POSTED_AGEFACTOR (3600.0)
    mTopScore = ((int) mUpVotes - (int) mDownVotes);
    
    if (mTopScore > 0)
    {
        // score drops with time.
        mHotScore =  mTopScore / pow(POSTED_AGESHIFT + age_secs / POSTED_AGEFACTOR, 1.5);
    }
    else
    {
        // gets more negative with time.
        mHotScore =  mTopScore * pow(POSTED_AGESHIFT + age_secs / POSTED_AGEFACTOR, 1.5);
    }
    
    mNewScore = -age_secs;
    return true;
 }

/********************************************************************************************/
/********************************************************************************************/

bool p3Posted::createGroup(uint32_t &token, RsPostedGroup &group)
{
	std::cerr << "p3Posted::createGroup()" << std::endl;

	RsGxsPostedGroupItem* grpItem = new RsGxsPostedGroupItem();
	grpItem->fromPostedGroup(group, true);


	RsGenExchange::publishGroup(token, grpItem);
	return true;
}


bool p3Posted::updateGroup(uint32_t &token, RsPostedGroup &group)
{
	std::cerr << "p3Posted::updateGroup()" << std::endl;

	RsGxsPostedGroupItem* grpItem = new RsGxsPostedGroupItem();
	grpItem->fromPostedGroup(group, true);


	RsGenExchange::updateGroup(token, grpItem);
	return true;
}

bool p3Posted::createPost(uint32_t &token, RsPostedPost &msg)
{
	std::cerr << "p3Posted::createPost() GroupId: " << msg.mMeta.mGroupId;
	std::cerr << std::endl;

	RsGxsPostedPostItem* msgItem = new RsGxsPostedPostItem();
	//msgItem->mPost = msg;
	//msgItem->meta = msg.mMeta;
	msgItem->fromPostedPost(msg, true);
		
	
	RsGenExchange::publishMsg(token, msgItem);
	return true;
}

bool p3Posted::subscribeToBoard( const RsGxsGroupId& boardId, bool subscribe )
{
    uint32_t token;

    if( !RsGenExchange::subscribeToGroup(token, boardId,subscribe) || waitToken(token) != RsTokenService::COMPLETE )
            return false;

    return true;
}

bool p3Posted::getBoardsInfo(
        const std::list<RsGxsGroupId>& boardsIds,
        std::vector<RsPostedGroup>& groupsInfo )
{
	uint32_t token;
	RsTokReqOptions opts;
	opts.mReqType = GXS_REQUEST_TYPE_GROUP_DATA;

    if(boardsIds.empty())
    {
		if( !requestGroupInfo(token, opts) || waitToken(token) != RsTokenService::COMPLETE )
            return false;
    }
    else
    {
		if( !requestGroupInfo(token, opts, boardsIds) || waitToken(token) != RsTokenService::COMPLETE )
            return false;
    }

	return getGroupData(token, groupsInfo) && !groupsInfo.empty();
}

bool p3Posted::getBoardAllContent( const RsGxsGroupId& groupId,
                                   std::vector<RsPostedPost>& posts,
                                   std::vector<RsGxsComment>& comments,
                                   std::vector<RsGxsVote>& votes )
{
	uint32_t token;
	RsTokReqOptions opts;
	opts.mReqType = GXS_REQUEST_TYPE_MSG_DATA;

	if( !requestMsgInfo(token, opts, std::list<RsGxsGroupId>({groupId})) || waitToken(token) != RsTokenService::COMPLETE )
		return false;

	return getPostData(token, posts, comments, votes);
}

bool p3Posted::getRelatedComments( const RsGxsGroupId& gid,const std::set<RsGxsMessageId>& messageIds, std::vector<RsGxsComment> &comments )
{
    std::vector<RsGxsGrpMsgIdPair> msgIds;
    for (auto& msg:messageIds)
        msgIds.push_back(RsGxsGrpMsgIdPair(gid,msg));

    RsTokReqOptions opts;
    opts.mReqType = GXS_REQUEST_TYPE_MSG_RELATED_DATA;
    opts.mOptions = RS_TOKREQOPT_MSG_THREAD | RS_TOKREQOPT_MSG_LATEST;

    uint32_t token;
    if( !requestMsgRelatedInfo(token, opts, msgIds) || waitToken(token) != RsTokenService::COMPLETE )
        return false;

    return getRelatedComments(token,comments);
}
bool p3Posted::getBoardContent( const RsGxsGroupId& groupId,
                                const std::set<RsGxsMessageId>& contentsIds,
                                std::vector<RsPostedPost>& posts,
                                std::vector<RsGxsComment>& comments,
                                std::vector<RsGxsVote>& votes )
{
	uint32_t token;
	RsTokReqOptions opts;
	opts.mReqType = GXS_REQUEST_TYPE_MSG_DATA;

	GxsMsgReq msgIds;
	msgIds[groupId] = contentsIds;

	if( !requestMsgInfo(token, opts, msgIds) ||
	        waitToken(token) != RsTokenService::COMPLETE ) return false;

	return getPostData(token, posts, comments, votes);
}

bool p3Posted::getBoardPostSummaries(
        const RsGxsGroupId& groupId,
        std::vector<RsMsgMetaData>& summaries )
{
	uint32_t token;
	RsTokReqOptions opts;
	opts.mReqType = GXS_REQUEST_TYPE_MSG_META;

	if( !requestMsgInfo(token, opts, std::list<RsGxsGroupId>({groupId})) ||
	        waitToken(token, std::chrono::seconds(5)) != RsTokenService::COMPLETE )
		return false;

	GxsMsgMetaMap metaMap;
	if( !RsGenExchange::getMsgMeta(token, metaMap) ) return false;

	summaries.clear();
	for( const auto& meta : metaMap[groupId] )
		if( meta.mParentId.isNull() ) summaries.push_back(meta);

	return true;
}

bool p3Posted::getBoardsSummaries(std::list<RsGroupMetaData>& boards )
{
	uint32_t token;
	RsTokReqOptions opts;
	opts.mReqType = GXS_REQUEST_TYPE_GROUP_META;
	if( !requestGroupInfo(token, opts) || waitToken(token) != RsTokenService::COMPLETE ) return false;

	return getGroupSummary(token, boards);
}

bool p3Posted::getBoardsServiceStatistics(GxsServiceStatistic& stat)
{
    uint32_t token;
	if(!RsGxsIfaceHelper::requestServiceStatistic(token) || waitToken(token) != RsTokenService::COMPLETE)
        return false;

    return RsGenExchange::getServiceStatistic(token,stat);
}


bool p3Posted::getBoardStatistics(const RsGxsGroupId& boardId,GxsGroupStatistic& stat)
{
	uint32_t token;
	if(!RsGxsIfaceHelper::requestGroupStatistic(token, boardId) || waitToken(token) != RsTokenService::COMPLETE)
        return false;

    return RsGenExchange::getGroupStatistic(token,stat);
}

bool p3Posted::createBoardV2(
        const std::string& board_name,
        const std::string& board_description,
        const RsGxsImage& board_image,
        const RsGxsId& authorId,
        RsGxsCircleType circleType,
        const RsGxsCircleId& circleId,
        RsGxsGroupId& boardId,
        std::string& errorMessage )
{
    const auto fname = __PRETTY_FUNCTION__;
    const auto failure = [&](const std::string& err)
    {
        errorMessage = err;
        RsErr() << fname << " " << err << std::endl;
        return false;
    };

    if(!authorId.isNull() && !rsIdentity->isOwnId(authorId))
        return failure("authorId must be either null, or of an owned identity");

    if(        circleType != RsGxsCircleType::PUBLIC
            && circleType != RsGxsCircleType::EXTERNAL
            && circleType != RsGxsCircleType::NODES_GROUP
            && circleType != RsGxsCircleType::LOCAL
            && circleType != RsGxsCircleType::YOUR_EYES_ONLY)
        return failure("circleType has invalid value");

    switch(circleType)
    {
    case RsGxsCircleType::EXTERNAL:
        if(circleId.isNull())
            return failure("circleType is EXTERNAL but circleId is null");
        break;
    case RsGxsCircleType::NODES_GROUP:
    {
        RsGroupInfo ginfo;

        if(!rsPeers->getGroupInfo(RsNodeGroupId(circleId), ginfo))
            return failure( "circleType is NODES_GROUP but circleId does not correspond to an actual group of friends" );
        break;
    }
    default:
        if(!circleId.isNull())
            return failure( "circleType requires a null circleId, but a non null circleId (" + circleId.toStdString() + ") was supplied" );
        break;
    }

    // Create a consistent posted group meta from the information supplied
    RsPostedGroup board;

    board.mMeta.mGroupName = board_name;
    board.mMeta.mAuthorId = authorId;
    board.mMeta.mCircleType = static_cast<uint32_t>(circleType);

    board.mMeta.mSignFlags = GXS_SERV::FLAG_GROUP_SIGN_PUBLISH_NONEREQ | GXS_SERV::FLAG_AUTHOR_AUTHENTICATION_REQUIRED;
    board.mMeta.mGroupFlags = GXS_SERV::FLAG_PRIVACY_PUBLIC;

    board.mMeta.mCircleId.clear();
    board.mMeta.mInternalCircle.clear();

    switch(circleType)
    {
    case RsGxsCircleType::NODES_GROUP:
        board.mMeta.mInternalCircle = circleId; break;
    case RsGxsCircleType::EXTERNAL:
        board.mMeta.mCircleId = circleId; break;
    default: break;
    }

    board.mGroupImage = board_image;
    board.mDescription = board_description;

    RsGenericSerializer::SerializeContext ctx;
    board.serial_process(RsGenericSerializer::SIZE_ESTIMATE,ctx);

    if(ctx.mSize > 200000)
        return failure("Maximum size of 200000 bytes exceeded for board.");

    bool res = createBoard(board);

    if(res)
        boardId = board.mMeta.mGroupId;

    return res;
}

bool p3Posted::createBoard(RsPostedGroup& board)
{
	uint32_t token;
	if(!createGroup(token, board))
	{
		std::cerr << __PRETTY_FUNCTION__ << "Error! Failed creating group." << std::endl;
		return false;
	}

	if(waitToken(token,std::chrono::milliseconds(5000)) != RsTokenService::COMPLETE)
	{
		std::cerr << __PRETTY_FUNCTION__ << "Error! GXS operation failed." << std::endl;
		return false;
	}

	if(!RsGenExchange::getPublishedGroupMeta(token, board.mMeta))
	{
		std::cerr << __PRETTY_FUNCTION__ << "Error! Failure getting updated " << " group data." << std::endl;
		return false;
	}

	return true;
}

bool p3Posted::createPost(const RsPostedPost& post,RsGxsMessageId& post_id)
{
    std::cerr << "p3Posted::createPost() GroupId: " << post.mMeta.mGroupId;
    std::cerr << std::endl;

    RsGxsPostedPostItem *msgItem = new RsGxsPostedPostItem();

    uint32_t token;

        auto msg(post);
        msgItem->fromPostedPost(msg, true);
        RsGenExchange::publishMsg(token, msgItem);

    if(waitToken(token) != RsTokenService::COMPLETE)
    {
        std::cerr << __PRETTY_FUNCTION__ << "Error! GXS operation failed." << std::endl;
        return false;
    }

    if(!RsGenExchange::getPublishedMsgMeta(token, msg.mMeta))
    {
        std::cerr << __PRETTY_FUNCTION__ << "Error! Failure getting updated " << " group data." << std::endl;
        return false;
    }

    std::cerr << "New post created, with message ID " << msg.mMeta.mMsgId << std::endl;
    post_id = msg.mMeta.mMsgId;

    return true;
}


bool p3Posted::voteForPost(const RsGxsGroupId& boardId, const RsGxsMessageId& postMsgId, const RsGxsId& authorId, RsGxsVoteType vote, RsGxsMessageId& voteId, std::string& errorMessage )
{
    RsGxsVote vote_msg;

    vote_msg.mMeta.mGroupId  = boardId;
    vote_msg.mMeta.mThreadId = postMsgId;
    vote_msg.mMeta.mParentId = postMsgId;
    vote_msg.mMeta.mAuthorId = authorId;
    vote_msg.mVoteType       = (vote==RsGxsVoteType::UP)?GXS_VOTE_UP:GXS_VOTE_DOWN;

    return this->vote(vote_msg,voteId,errorMessage);
}

bool p3Posted::voteForComment(const RsGxsGroupId& boardId,
                              const RsGxsMessageId& postId,
                              const RsGxsMessageId& commentId,
                              const RsGxsId& authorId,
                              RsGxsVoteType vote,
                              RsGxsMessageId& voteId,
                              std::string& errorMessage )
{
    RsGxsVote vote_msg;

    vote_msg.mMeta.mGroupId  = boardId;
    vote_msg.mMeta.mThreadId = postId;
    vote_msg.mMeta.mParentId = commentId;
    vote_msg.mMeta.mAuthorId = authorId;
    vote_msg.mVoteType       = (vote==RsGxsVoteType::UP)?GXS_VOTE_UP:GXS_VOTE_DOWN;

    return this->vote(vote_msg,voteId,errorMessage);
}

bool p3Posted::vote(const RsGxsVote& vote,RsGxsMessageId& voteId,std::string& errorMessage)
{
    // 0 - Do some basic tests

    if(!rsIdentity->isOwnId(vote.mMeta.mAuthorId))	// This is ruled out before waitToken complains. Not sure it's needed.
    {
        std::cerr << __PRETTY_FUNCTION__ << ": vote submitted with an ID that is not yours! This cannot work." << std::endl;
        return false;
    }

    // 1 - Retrieve the parent message metadata and check if it's already voted. This should be pretty fast
    //     thanks to the msg meta cache.

    uint32_t meta_token;
    RsTokReqOptions opts;
    GxsMsgReq msgReq;
    msgReq[vote.mMeta.mGroupId] = { vote.mMeta.mParentId };

    opts.mReqType = GXS_REQUEST_TYPE_MSG_META;

    std::list<RsGxsGroupId> groupIds({vote.mMeta.mGroupId});

    if( !requestMsgInfo(meta_token, opts, msgReq) || waitToken(meta_token) != RsTokenService::COMPLETE)
    {
        std::cerr << __PRETTY_FUNCTION__ << " Error! GXS operation failed." << std::endl;
        return false;
    }

    GxsMsgMetaMap msgMetaInfo;
    if(!RsGenExchange::getMsgMeta(meta_token,msgMetaInfo) || msgMetaInfo.size() != 1 || msgMetaInfo.begin()->second.size() != 1)
    {
        errorMessage = "Failure to find parent post!" ;
        return false;
    }

    if(msgMetaInfo.begin()->second.front().mMsgStatus & GXS_SERV::GXS_MSG_STATUS_VOTE_MASK)
    {
        errorMessage = "Post has already been voted" ;
        return false;
    }

    // 2 - create the vote, and get back the vote Id from RsGenExchange

    uint32_t vote_token;

    RsGxsVoteItem* msgItem = new RsGxsVoteItem(getServiceInfo().serviceTypeUInt16());
    msgItem->mMsg = vote;
    msgItem->meta = vote.mMeta;

    publishMsg(vote_token, msgItem);

    if(waitToken(vote_token) != RsTokenService::COMPLETE)
    {
        std::cerr << __PRETTY_FUNCTION__ << " Error! GXS operation failed." << std::endl;
        return false;
    }
    RsMsgMetaData vote_meta;
    if(!RsGenExchange::getPublishedMsgMeta(vote_token, vote_meta))
    {
        errorMessage = "Failure getting generated vote data.";
        return false;
    }

    voteId = vote_meta.mMsgId;

    // 3 - update the parent message vote status

    uint32_t status_token;
    uint32_t vote_flag = (vote.mVoteType == GXS_VOTE_UP)?(GXS_SERV::GXS_MSG_STATUS_VOTE_UP):(GXS_SERV::GXS_MSG_STATUS_VOTE_DOWN);

    setMsgStatusFlags(status_token, RsGxsGrpMsgIdPair(vote.mMeta.mGroupId,vote.mMeta.mParentId), vote_flag, GXS_SERV::GXS_MSG_STATUS_VOTE_MASK);

    if(waitToken(status_token) != RsTokenService::COMPLETE)
    {
        std::cerr << __PRETTY_FUNCTION__ << " Error! GXS operation failed." << std::endl;
        return false;
    }

    return true;
}

bool p3Posted::setPostReadStatus(const RsGxsGrpMsgIdPair &msgId, bool read)
{
    return setCommentReadStatus(msgId,read);
}
bool p3Posted::setPostReadStatus(const RsGxsGroupId& boardId, const std::vector<RsGxsMessageId>& msgIds, bool read)
{
    if(msgIds.empty())
        return true;

    uint32_t mask   = GXS_SERV::GXS_MSG_STATUS_GUI_NEW | GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD;
    uint32_t status = read ? 0 : GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD;

    // Queue every status change at once. They are all drained together by a
    // single processMsgMetaChanges() tick (one DB transaction), instead of one
    // blocking request + one detached thread + one event per message.
    std::vector<uint32_t> tokens;
    tokens.reserve(msgIds.size());

    for(const RsGxsMessageId& msgId : msgIds)
    {
        uint32_t token;
        setMsgStatusFlags(token, RsGxsGrpMsgIdPair(boardId, msgId), status, mask);
        tokens.push_back(token);
    }

    // They all normally complete in the same tick, but do not rely on the
    // completion order: wait on every token. All the waits after the first
    // completed one return immediately.
    for(uint32_t token : tokens)
        waitToken(token, std::chrono::milliseconds(30000));

    RsGxsGrpMsgIdPair p;
    for(uint32_t token : tokens)
        acknowledgeMsg(token, p);

    // One single event for the whole batch, carrying the affected message ids
    // so that consumers (GUI, webUI) can update their view without reloading
    // the whole board.
    if(rsEvents)
    {
        auto ev = std::make_shared<RsGxsPostedEvent>();
        ev->mPostedGroupId   = boardId;
        ev->mPostedMsgIds    = msgIds;
        ev->mPostedMsgsRead  = read;
        ev->mPostedEventCode = RsPostedEventCode::READ_STATUS_CHANGED;
        rsEvents->postEvent(ev);
    }

    return true;
}
bool p3Posted::setCommentReadStatus(const RsGxsGrpMsgIdPair &msgId, bool read)
{
    uint32_t token;

    setMessageReadStatus(token,msgId,read);

    if(waitToken(token) != RsTokenService::COMPLETE)
    {
        std::cerr << __PRETTY_FUNCTION__ << " Error! GXS operation failed." << std::endl;
        return false;
    }
    RsGxsGrpMsgIdPair p;
    acknowledgeMsg(token,p);
    return true;
}

bool p3Posted::createPostV2(
        const RsGxsGroupId & boardId,
        const std::string & title,
        const std::string & link,
        const std::string & notes,
        const RsGxsId & authorId,
        const RsGxsImage & image,
        const RsGxsMessageId & origPostId,
        RsGxsMessageId & postId,
        std::string & error_message )
{
    constexpr auto fname = __PRETTY_FUNCTION__;
    const auto failure = [&](const std::string & err)
    {
        error_message = err;
        RsErr() << fname << "  " << err << std::endl;
        return false;
    };

    // ---- 1. Verify the board exists and we can publish to it ----
    std::vector<RsPostedGroup> boardsInfo;
    if( !getBoardsInfo(std::list<RsGxsGroupId>({boardId}), boardsInfo)
            || boardsInfo.empty() )
        return failure("Board with Id " + boardId.toStdString()
                       + " does not exist.");
    if( !(boardsInfo[0].mMeta.mSubscribeFlags & GXS_SERV::GROUP_SUBSCRIBE_PUBLISH) )
        return failure("You cannot post to board with Id "
                       + boardId.toStdString() + ": missing publish rights!");

    // ---- 2. If editing, resolve the root of the version chain ----
    RsGxsMessageId top_level_parent;   // left null on purpose for a fresh post
    if(!origPostId.isNull())
    {
        // [FIX] Optimization: Use getMsgMeta instead of getBoardContent to avoid
        // deserializing the full payload (images, files) just to read metadata.
        uint32_t meta_token;
        RsTokReqOptions opts;
        opts.mReqType = GXS_REQUEST_TYPE_MSG_META;
        GxsMsgReq msgIds;
        msgIds[boardId] = {origPostId};
        
        if (!requestMsgInfo(meta_token, opts, msgIds) || 
            waitToken(meta_token) != RsTokenService::COMPLETE)
            return failure("Failed to retrieve original post metadata");

        GxsMsgMetaMap metaMap;
        if (!RsGenExchange::getMsgMeta(meta_token, metaMap))
            return failure("Failed to parse original post metadata");

        auto& metas = metaMap[boardId];
        if (metas.empty()) 
            return failure("Original post not found");

        const RsMsgMetaData& origMeta = metas.front();
        
        // ---- Security check: only the original author can edit ----
        if(origMeta.mAuthorId != authorId)
            return failure("Editor identity and creator doesn't match "
                           + authorId.toStdString() + " != "
                           + origMeta.mAuthorId.toStdString());

        // ---- Flatten the version tree ----
        top_level_parent = origMeta.mOrigMsgId;
        if(top_level_parent.isNull())
            top_level_parent = origPostId;
    }

    // ---- 3. Build and publish the new (possibly-edited) post ----
    RsPostedPost post;
    post.mMeta.mGroupId    = boardId;
    post.mMeta.mOrigMsgId  = top_level_parent;   // null for new, root id for edit
    post.mMeta.mMsgName    = title;
    post.mMeta.mAuthorId   = authorId;
    post.mMeta.mParentId.clear(); // Important: prevents createMessageSignatures() treating it as a comment
    post.mLink  = link;
    post.mNotes = notes;
    post.mImage = image;

    uint32_t token;
    if( !createPost(token, post)
            || waitToken(token) != RsTokenService::COMPLETE )
        return failure("GXS operation failed");

    if( !RsGenExchange::getPublishedMsgMeta(token, post.mMeta) )
    {
        // [FIX] Error handling: The post WAS successfully published to the network, 
        // but we failed to retrieve its generated metadata/ID. Returning false here 
        // would cause the caller to assume failure and potentially retry, creating 
        // duplicate posts. We return true to prevent duplicates, leaving postId null.
        error_message = "Post created but failed to retrieve ID";
        RsErr() << fname << " " << error_message << std::endl;
        return true; 
    }
    
    postId = post.mMeta.mMsgId;
    return true;
}

bool p3Posted::createCommentV2(
        const RsGxsGroupId&   boardId,
        const RsGxsMessageId& postId,
        const std::string&    comment,
        const RsGxsId&        authorId,
        const RsGxsMessageId& parentId,
        const RsGxsMessageId& origCommentId,
        RsGxsMessageId&       commentMessageId,
        std::string&          errorMessage )
{
    constexpr auto fname = __PRETTY_FUNCTION__;
    const auto failure = [&](const std::string& err)
    {
        errorMessage = err;
        RsErr() << fname << " " << err << std::endl;
        return false;
    };

    if(boardId.isNull()) return  failure("boardId cannot be null");
    if(postId.isNull()) return  failure("postId cannot be null");
    if(parentId.isNull()) return failure("parentId cannot be null");

    std::vector<RsPostedGroup> channelsInfo;
    if(!getBoardsInfo(std::list<RsGxsGroupId>({boardId}),channelsInfo))
        return failure( "Channel with Id " + boardId.toStdString() + " does not exist." );

    std::vector<RsPostedPost> posts;
    std::vector<RsGxsComment> comments;
    std::vector<RsGxsVote> votes;

    if(!getBoardContent( boardId, std::set<RsGxsMessageId>({postId}), posts, comments, votes) )
        return failure( "You cannot comment post " + postId.toStdString() + " of channel with Id " + boardId.toStdString() + ": this post does not exists locally!" );

    // check that the post thread Id is actually that of a post thread

    if(posts.size() != 1 || !posts[0].mMeta.mParentId.isNull())
        return failure( "You cannot comment post " + postId.toStdString() +
                        " of channel with Id " + boardId.toStdString() +
                        ": supplied postId is not a thread, or parentMsgId is"
                        " not a comment!");

    if(!getBoardContent(  boardId, std::set<RsGxsMessageId>({parentId}), posts, comments, votes) )// does the post parent exist?
        return failure( "You cannot comment post " + parentId.toStdString() + ": supplied parent doesn't exists locally!" );

    if(!origCommentId.isNull())
    {
        std::set<RsGxsMessageId> s({origCommentId});
        std::vector<RsGxsComment> cmts;

        if( !getBoardContent(boardId, s, posts, cmts, votes) || comments.size() != 1 )
            return failure( "You cannot edit comment " +
                            origCommentId.toStdString() +
                            " of channel with Id " + boardId.toStdString() +
                            ": this comment does not exist locally!");

        const RsGxsId& commentAuthor = comments[0].mMeta.mAuthorId;

        if(commentAuthor != authorId)
            return failure( "Editor identity and creator doesn't match "
                            + authorId.toStdString() + " != "
                            + commentAuthor.toStdString() );
    }

    if(!rsIdentity->isOwnId(authorId)) // is the author ID actually ours?
        return failure( "You cannot comment to channel with Id " +
                        boardId.toStdString() + " with identity " +
                        authorId.toStdString() + " because it is not yours." );

    // Now create the comment
    RsGxsComment cmt;
    cmt.mMeta.mGroupId  = boardId;
    cmt.mMeta.mThreadId = postId;
    cmt.mMeta.mParentId = parentId;
    cmt.mMeta.mAuthorId = authorId;
    cmt.mMeta.mOrigMsgId = origCommentId;
    cmt.mComment = comment;

    uint32_t token;
    if(!createNewComment(token, cmt))
        return failure("createNewComment failed");

    RsTokenService::GxsRequestStatus wSt = waitToken(token);
    if(wSt != RsTokenService::COMPLETE)
        return failure( "GXS operation waitToken failed with: " + std::to_string(wSt) );

    if(!RsGenExchange::getPublishedMsgMeta(token, cmt.mMeta))
        return failure("Failure getting created comment data.");

    commentMessageId = cmt.mMeta.mMsgId;
    return true;
}

bool p3Posted::editBoard(RsPostedGroup& board)
{
	uint32_t token;
	if(!updateGroup(token, board))
	{
		std::cerr << __PRETTY_FUNCTION__ << " Error! Failed updating group." << std::endl;
		return false;
	}

	if(waitToken(token) != RsTokenService::COMPLETE)
	{
		std::cerr << __PRETTY_FUNCTION__ << " Error! GXS operation failed." << std::endl;
		return false;
	}

	if(!RsGenExchange::getPublishedGroupMeta(token, board.mMeta))
	{
		std::cerr << __PRETTY_FUNCTION__ << " Error! Failure getting updated " << " group data." << std::endl;
		return false;
	}

	return true;
}

RsPosted::~RsPosted() = default;
RsGxsPostedEvent::~RsGxsPostedEvent() = default;
