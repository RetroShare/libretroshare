/*******************************************************************************
 * libretroshare/src/chat: distantchat.h                                       *
 *                                                                             *
 * libretroshare: retroshare core library                                      *
 *                                                                             *
 * Copyright 2015 by Cyril Soler <csoler@users.sourceforge.net>                *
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
#pragma once

// Generic tunnel service
//
// Preconditions:
//	* the secured tunnel service takes care of:
//		- tunnel health: tunnels are kept alive using special items, re-openned when necessary, etc.
//		- transport: items are ACK-ed and re-sent if never received
//		- encryption: items are all encrypted and authenticated using PFS(DH)+HMAC(sha1)+AES(128)
//	* each tunnel is associated to a specific pair of GxsIds on both sides.
//	* client services must register to the secured tunnel service if they want to use it.
//	* multiple services can use the same tunnel. Items contain a service Id that is obtained when registering to the secured tunnel service.
//
// GUI
//	* the GUI should show for each tunnel:
//		- starting and ending GXS ids
//		- tunnel status (can talk, closed from distant peer, locally closed, etc)
//		- amount of data that is transferred in the tunnel
//		- number of pending items (and total size)
//		- number ACKed items both ways.
//
//	  We use an additional tab "Authenticated tunnels" in the statistics->turtle window for that purpose.
//
// There are two layers:
//    - GxsTunnel layer  : a GxsTunnelId designate a tunnel between one pair of GxsIds, and can be used by multiple services
//    - Turtle VPID layer: multiple turtle tunnels can be used, each with its own encryption key, only the best one is kepts for sending data
//
//    Generally speaking we try to separate the two layers as much as possible, but this is not always possible, especially in order to
//    keep backward compatibility.
//
// GxsTunnel layer:
//
//   Interaction with services:
//
//    * Services request tunnels from/to given GxsIds. When ready, they get a handle (type = RsGxsTunnelId)
//	  * Services send data in the tunnel using the tunnel Id.
//
//      Data is send to a service ID (could be any existing service ID). The endpoint of the tunnel must register each service, in order to
//	    allow the data to be transmitted/sent from/to that service. Otherwise an error is issued and the data is dropped.
//
// Virtual Peer Id layer.
//
//   Traffic management
//      * each GxsTunnel may have multiple turtle virtual peer ids, all going to the same destination
//      * because tunnels may be aksed both ways, the VPIDs can be both ways as well
//      * a tunnel management pass updateTunnels() takes care of
//          - checking which vpid is the best for each tunnel to use
//          - sending keep-alive packets to the VPIDs
//          - closing dead server-side tunnels that are unused
//          - asking new tunnels for client-side tunnels that have no VPIDs
//		* VPIDs a "alive" as long as data is received from them.
//
//   Encryption
//	    * for each VPID a random key is established using a signed DH key exchange for each connection (establishment of a new virtual peer)
//		* each VPID encrypts its own traffic using AES-128 and random IV
//	    * encrypted items are authenticated with HMAC(sha1).
//	    * DH public keys are the only chunks of data that travel un-encrypted along the tunnel. They are
//        signed to avoid any MITM interactions. No time-stamp is used in DH exchange since a replay attack would not work.
//
//   Turtle Hash requests
//
//		* The hash for that VP only depends on the server GXS id at server side, which is our
//			own ID at server side, and destination ID at client side. What happens if two different clients request to talk to the same GXS id? (same hash)
//			They should use different virtual peers, so it should be ok. 
//
//                 Turtle hash:   [ 0 ---------------15 16---19 ]
//                                      Destination      Random
//
//		    We use 16 bytes to target the exact destination of the hash. The source part is just 4 arbitrary bytes that need to be different for all source
//                 IDs that come from the same peer, which is quite likely to be sufficient. The real source of the tunnel will make itself known when sending the 
//                 DH key.
//
//      
//	RequestTunnel(source_own_id,destination_id)                                                                                  -
//                            |                                                                                                  |
//                            +---------------------------> p3Turtle::monitorTunnels(  [destination_id | 4 random bytes]  )      |
//                                                                            |                                                  |
//                                                                   [Turtle async work] -------------------+                    | Turtle layer: multiple virtual peer id
//                                                                            |                             |                    |
//      handleTunnelRequest() <-----------------------------------------------+                             |                    |
//                |                                                                                         |                    |
//                +---------------- keep record in _gxs_tunnel_virtual_peer_id, initiate DH exchange        |                    |
//                                                                                                          |                    |
//      handleDHPublicKey()   <-----------------------------------------------------------------------------+                    |
//                |                                                                                                              |
//                +---------------- compute the encryption key for that virtual peer                                             |
//                |                                                                                                              |
//                +---------------- once DH exchange is done, the two peers are known => each VPID has a unique Gxs tunnel id.   |
//                                                                                                                               -
//              tick()                                                                                                           |
//                |                                                                                                              |
//                +---------------- updateTunnels()                     # check stunnel health, avaiable VPIDs, etc.             | GxsTunnelId level: one active virtual peer id, one tunnel id
//                                      |                                                                                        |
//                                      +--------- notifyClientService  # notify dead tunnels, tunnels with new state            |
//                                                                                                                               |

#include <turtle/turtleclientservice.h>
#include <retroshare/rsgxstunnel.h>
#include <services/p3service.h>
#include <gxstunnel/rsgxstunnelitems.h>

class RsGixs ;

static const uint32_t GXS_TUNNEL_AES_KEY_SIZE = 16 ;

class p3GxsTunnelService: public RsGxsTunnelService, public RsTurtleClientService, public p3Service
{
public:
    explicit p3GxsTunnelService(RsGixs *pids) ;
    virtual void connectToTurtleRouter(p3turtle *) override;

    uint16_t serviceId() const override { return RS_SERVICE_TYPE_GXS_TUNNEL ; }

    // Creates the invite if the public key of the distant peer is available.
    // Om success, stores the invite in the map above, so that we can respond to tunnel requests.
    //
    virtual bool requestSecuredTunnel(const RsGxsId& to_id,const RsGxsId& from_id,RsGxsTunnelId& tunnel_id,uint32_t service_id,uint32_t& error_code) override ;
    virtual bool closeExistingTunnel(const RsGxsTunnelId &tunnel_id,uint32_t service_id) override ;
    virtual bool getTunnelsInfo(std::vector<GxsTunnelInfo>& infos) override ;
    virtual bool getTunnelInfo(const RsGxsTunnelId& tunnel_id,GxsTunnelInfo& info) override ;
    virtual bool sendData(const RsGxsTunnelId& tunnel_id,uint32_t service_id,const uint8_t *data,uint32_t size) override ;
    virtual bool registerClientService(uint32_t service_id,RsGxsTunnelClientService *service) override ;

    // derived from p3service
    
    virtual int tick() override;
    virtual RsServiceInfo getServiceInfo() override;

    enum class GxsTunnelVirtualPeerIdStatus: uint8_t {
        DH_TODO  = 0x00,
        DH_HALF  = 0x01,
        DH_DONE  = 0x02,
    };

private:
    void flush() ;
    virtual void handleIncomingItem(const TurtleVirtualPeerId &virtual_peer_id, RsGxsTunnelItem *) ;
    
    class GxsTunnelPeerInfo
    {
    public:
        GxsTunnelPeerInfo()
            : last_contact(0), last_keep_alive_sent(0),last_tunnel_campain(0), status(GxsTunnelStatus::UNKNOWN), total_sent(0), total_received(0)
        {
        }

        rstime_t last_contact ; 		// used to keep track of working connexion
        rstime_t last_keep_alive_sent ;	// last time we sent a keep alive packet.
        rstime_t last_tunnel_campain ;	// last time we asked turtle for new tunnels

        GxsTunnelStatus status ;                              // info: do we have a working VPID ?
        std::set<RsPeerId> virtual_peer_ids;                  // available turtle virtual peer ids for that tunnel. We always use the smallest one.
        RsGxsId to_gxs_id;                                    // gxs id we're talking to
        RsGxsId own_gxs_id ;                                  // gxs id we're using to talk.
        TurtleFileHash local_hash ;                           // hash that is used locally with turtle.
        TurtleFileHash remote_hash ;                          // hash that is used remotely with turtle. Actually unused, except for debugging.
        std::set<uint32_t> local_services;                    // services for which the tunnel was requested locally
        std::set<uint32_t> remote_services;					  // services for which we're acting as server (meaning requested remotely)
        std::map<uint64_t,rstime_t> received_data_prints ;    // list of recently received messages, to avoid duplicates. Kept for 20 mins at most.
        uint32_t total_sent ;                                 // total data sent to this peer
        uint32_t total_received ;                             // total data received by this peer
    };

    class GxsTunnelDHInfo
    {
    public:
        GxsTunnelDHInfo() : dh(nullptr), direction(0), status(GxsTunnelVirtualPeerIdStatus::DH_TODO), last_dh_restart(0), last_data_TS(0), dropped_packets(0)
        {}

        DH *dh ;
        RsGxsId to_gxs_id ;			// normally the tunnel_id should be enough, but when acting as server, the id is only known after the DH exchange.
        RsGxsId own_gxs_id ;
        RsGxsTunnelId tunnel_id ;	// this is a proxy, since we can always recompute that from the two previous values.
        RsTurtleGenericTunnelItem::Direction direction ;
        GxsTunnelVirtualPeerIdStatus status ;
        TurtleFileHash hash ;
        rstime_t last_dh_restart ;  // throttles DH restarts triggered by undecryptable packets
        rstime_t last_data_TS ;     // last data packet seen
        uint32_t dropped_packets ;  // undecryptable packets dropped since the last DH restart

        unsigned char aes_key[GXS_TUNNEL_AES_KEY_SIZE] ;

    private:
        GxsTunnelDHInfo& operator=(const GxsTunnelDHInfo&) { return *this; }	// make the object non-copyiable
        GxsTunnelDHInfo(const GxsTunnelDHInfo&) {}								// make the object non-copyiable
    };

    struct GxsTunnelData
    {
        RsGxsTunnelDataItem *data_item ;
        rstime_t             last_sending_attempt ;
    };
    
    // This maps contains the current peers to talk to with distant chat.
    //
    std::map<RsGxsTunnelId,GxsTunnelPeerInfo> 		_gxs_tunnel_contacts ;		// current peers we can talk to
    std::map<TurtleVirtualPeerId,GxsTunnelDHInfo>   _gxs_tunnel_virtual_peer_ids ;	// current virtual peers. Used to figure out tunnels, etc.

    // List of items to be sent asap. Used to store items that we cannot pass directly to
    // sendTurtleData(), because of Mutex protection.

    std::list<GxsTunnelData> 				pendingGxsTunnelDataItems ;	// items that need provable transport and encryption
    std::list<RsGxsTunnelItem*> 		    pendingGxsTunnelItems ;		// items that do not need provable transport, yet need encryption
    std::list<RsGxsTunnelDHPublicKeyItem*> 	pendingDHItems ;		

    bool mVpidsChanged;

    // Overloaded from RsTurtleClientService

    virtual bool handleTunnelRequest(const RsFileHash &hash,const RsPeerId& peer_id) override;
    virtual void receiveTurtleData(const RsTurtleGenericTunnelItem *item,const RsFileHash& hash,const RsPeerId& virtual_peer_id,RsTurtleGenericTunnelItem::Direction direction) override;
    void addVirtualPeer(const TurtleFileHash&, const TurtleVirtualPeerId&,RsTurtleGenericTunnelItem::Direction dir) override;
    void removeVirtualPeer(const TurtleFileHash&, const TurtleVirtualPeerId&) override;
    
    // session handling handles
    
    void startClientGxsTunnelConnection(const RsGxsId &to_gxs_id, const RsGxsId& from_gxs_id, uint32_t service_id, RsGxsTunnelId &tunnel_id) ;
    void locked_restartDHSession(const RsPeerId &virtual_peer_id, const RsGxsId &own_gxs_id) ;

    // utility functions

    static TurtleFileHash randomHashFromDestinationGxsId(const RsGxsId& destination) ;
    static RsGxsId destinationGxsIdFromHash(const TurtleFileHash& sum) ;

    // Cryptography management
    
    void handleRecvDHPublicKey(RsGxsTunnelDHPublicKeyItem *item, const TurtleVirtualPeerId &vpid) ;
    bool locked_sendDHPublicKey(const DH *dh, const RsGxsId& own_gxs_id, const RsPeerId& virtual_peer_id) ;
    bool locked_initDHSessionKey(DH *&dh);
	uint64_t locked_getPacketCounter();
    void updateTunnels();

    TurtleVirtualPeerId virtualPeerIdFromHash(const TurtleFileHash& hash) ;	// ... and to a hash for p3turtle

    // item handling
    
    void handleRecvStatusItem(const TurtleVirtualPeerId& virtual_peer_id, RsGxsTunnelStatusItem *item) ;
    void handleRecvTunnelDataItem(const TurtleVirtualPeerId& virtual_peer_id,RsGxsTunnelDataItem *item) ;
    void handleRecvTunnelDataAckItem(RsGxsTunnelDataAckItem *item);
    
    // Comunication with Turtle service

    bool locked_sendEncryptedTunnelData(RsGxsTunnelItem *item) ; // warning: memory ownership is not captured
    bool locked_sendEncryptedVPIDData(const TurtleVirtualPeerId& virtual_peer_id, RsGxsTunnelItem *item);

    // Frees the data items of a tunnel that is being forgotten (no ACK can arrive any more).
    void locked_dropPendingData(const RsGxsTunnelId& tunnel_id) ;
    bool locked_sendClearTunnelData(RsGxsTunnelDHPublicKeyItem *item);	// this limits the usage to DH items. Others should be encrypted!
    
#ifndef V07_NON_BACKWARD_COMPATIBLE_CHANGE_004
    bool handleEncryptedData(const uint8_t *data_bytes, uint32_t data_size, const RsPeerId& virtual_peer_id) ;
#else
    bool handleEncryptedData(const uint8_t *data_bytes, uint32_t data_size, const RsPeerId& virtual_peer_id) ;
#endif

    // local data
    
    p3turtle 	*mTurtle ;
    RsGixs 		*mGixs ;
    RsMutex  	 mGxsTunnelMtx ;
    
	uint64_t mCurrentPacketCounter ;

    std::map<uint32_t,RsGxsTunnelClientService*> mRegisteredServices ;
    
    void debug_dump();

public:
	/// creates a unique tunnel ID from two GXS ids.
	static RsGxsTunnelId makeGxsTunnelId( const RsGxsId &own_id,
	                                      const RsGxsId &distant_id );
};

