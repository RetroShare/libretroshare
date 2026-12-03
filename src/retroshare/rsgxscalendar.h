/*******************************************************************************
 * libretroshare/src/retroshare: rsgxscalendar.h                               *
 *                                                                             *
 * libretroshare: retroshare core library                                      *
 *                                                                             *
 * Copyright (c) 2026 RetroShare Team                                          *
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

#include <string>
#include <list>
#include <vector>

#include "retroshare/rstokenservice.h"
#include "retroshare/rsgxsifacehelper.h"
#include "retroshare/rsgxscommon.h"
#include "retroshare/rsgxsflags.h"
#include "serialiser/rsserializable.h"
#include "util/rsmemory.h"

class RsGxsCalendar;

/**
 * Pointer to global instance of RsGxsCalendar service implementation.
 * Null when libretroshare is built without RS_USE_CALENDAR.
 * @jsonapi{development}
 */
extern RsGxsCalendar* rsGxsCalendar;

struct RsGxsCalendarGroup : RsSerializable, RsGxsGenericGroupData
{
	RsGxsCalendarGroup() {}

	std::string mDescription;

	/// @see RsSerializable
	virtual void serial_process(
	        RsGenericSerializer::SerializeJob j,
	        RsGenericSerializer::SerializeContext& ctx ) override
	{
		RS_SERIAL_PROCESS(mMeta);
		RS_SERIAL_PROCESS(mDescription);
	}

	~RsGxsCalendarGroup() override = default;
};

struct RsGxsCalendarMessage : RsSerializable, RsGxsGenericMsgData
{
	RsGxsCalendarMessage() {}

	std::string mIcsData;

	/// @see RsSerializable
	virtual void serial_process(
	        RsGenericSerializer::SerializeJob j,
	        RsGenericSerializer::SerializeContext& ctx ) override
	{
		RS_SERIAL_PROCESS(mMeta);
		RS_SERIAL_PROCESS(mIcsData);
	}

	~RsGxsCalendarMessage() override = default;
};

enum class RsCalendarEventCode: uint8_t
{
	UNKNOWN                         = 0x00,
	NEW_CALENDAR                    = 0x01, // emitted when new calendar is received
	UPDATED_CALENDAR                = 0x02, // emitted when existing calendar is updated
	NEW_EVENT                       = 0x03, // new event/task received (as a message payload in the calendar group)
	UPDATED_EVENT                   = 0x04, // event/task updated
	SUBSCRIBE_STATUS_CHANGED        = 0x05, // subscription status changed
	READ_STATUS_CHANGED             = 0x06, // event/task read status changed
};

struct RsGxsCalendarEvent: RsEvent
{
	RsGxsCalendarEvent(RsEventType type): RsEvent(type), mCalendarEventCode(RsCalendarEventCode::UNKNOWN) {}

	RsCalendarEventCode mCalendarEventCode;
	RsGxsGroupId mCalendarGroupId;
	RsGxsMessageId mCalendarMsgId;

	///* @see RsEvent @see RsSerializable
	void serial_process( RsGenericSerializer::SerializeJob j,RsGenericSerializer::SerializeContext& ctx) override
	{
		RsEvent::serial_process(j, ctx);

		RS_SERIAL_PROCESS(mCalendarEventCode);
		RS_SERIAL_PROCESS(mCalendarGroupId);
		RS_SERIAL_PROCESS(mCalendarMsgId);
	}
};

class RsGxsCalendar: public RsGxsIfaceHelper
{
public:
	explicit RsGxsCalendar(RsGxsIface& gxs) : RsGxsIfaceHelper(gxs) {}
	virtual ~RsGxsCalendar() = default;

	/**
	 * @brief Create a calendar. Blocking API.
	 * @jsonapi{development}
	 * @param[in] name Name of the calendar
	 * @param[in] description Description of the calendar
	 * @param[in] authorId Optional id of the author. Leave empty for an
	 *	anonymous calendar.
	 * @param[in] circleType Optional visibility rule, default public.
	 * @param[in] circleId If the calendar is not public specify the id of
	 *	the circle who can see the calendar.
	 * @param[in] internalCircle Optional internal (own friends) circle id
	 * @param[in] groupFlags Optional privacy flags, default public
	 * @param[out] calendarId Optional storage for the id of the created
	 *	calendar, meaningful only if creation succeeds.
	 * @param[out] errorMessage Optional storage for error message,
	 *	meaningful only if creation fails.
	 * @return false on error, true otherwise
	 */
	virtual bool createCalendar(
	        const std::string& name,
	        const std::string& description,
	        const RsGxsId&     authorId = RsGxsId(),
	        uint32_t           circleType = 0x0001,
	        const RsGxsCircleId& circleId = RsGxsCircleId(),
	        const RsGxsCircleId& internalCircle = RsGxsCircleId(),
	        uint32_t           groupFlags = GXS_SERV::FLAG_PRIVACY_PUBLIC,
	        RsGxsGroupId& calendarId = RS_DEFAULT_STORAGE_PARAM(RsGxsGroupId),
	        std::string&  errorMessage = RS_DEFAULT_STORAGE_PARAM(std::string)
	        ) = 0;

	/**
	 * @brief Update an existing calendar (name, description, circle...).
	 * Blocking API.
	 * @jsonapi{development}
	 * @param[in] calendarId Id of the calendar to update
	 * @param[in] name New name of the calendar
	 * @param[in] description New description of the calendar
	 * @param[in] authorId Optional id of the author
	 * @param[in] circleType Optional visibility rule, default public
	 * @param[in] circleId Optional circle id for restricted calendars
	 * @param[in] internalCircle Optional internal (own friends) circle id
	 * @param[in] groupFlags Optional privacy flags, default public
	 * @param[out] errorMessage Optional storage for error message,
	 *	meaningful only on failure
	 * @return false on error, true otherwise
	 */
	virtual bool updateCalendar(
	        const RsGxsGroupId& calendarId,
	        const std::string& name,
	        const std::string& description,
	        const RsGxsId&     authorId = RsGxsId(),
	        uint32_t           circleType = 0x0001,
	        const RsGxsCircleId& circleId = RsGxsCircleId(),
	        const RsGxsCircleId& internalCircle = RsGxsCircleId(),
	        uint32_t           groupFlags = GXS_SERV::FLAG_PRIVACY_PUBLIC,
	        std::string&  errorMessage = RS_DEFAULT_STORAGE_PARAM(std::string)
	        ) = 0;

	/**
	 * @brief Subscribe or unsubscribe to a calendar. Blocking API.
	 * @jsonapi{development}
	 * @param[in] calendarId Id of the calendar
	 * @param[in] subscribe true to subscribe, false to unsubscribe
	 * @param[out] errorMessage Optional storage for error message,
	 *	meaningful only on failure
	 * @return false on error, true otherwise
	 */
	virtual bool subscribeToCalendar(
	        const RsGxsGroupId& calendarId,
	        bool subscribe,
	        std::string& errorMessage = RS_DEFAULT_STORAGE_PARAM(std::string)
	        ) = 0;

	/**
	 * @brief Publish a new event/task (iCalendar data) in a calendar.
	 * Blocking API.
	 * @jsonapi{development}
	 * @param[in] calendarId Id of the calendar where to publish
	 * @param[in] icsData iCalendar (RFC 5545) payload, e.g. a VCALENDAR
	 *	containing one VEVENT or VTODO
	 * @param[in] authorId Optional id of the author
	 * @param[out] msgId Optional storage for the id of the published
	 *	message, meaningful only on success
	 * @param[out] errorMessage Optional storage for error message,
	 *	meaningful only on failure
	 * @return false on error, true otherwise
	 */
	virtual bool publishCalendarIcs(
	        const RsGxsGroupId& calendarId,
	        const std::string& icsData,
	        const RsGxsId& authorId = RsGxsId(),
	        RsGxsMessageId& msgId = RS_DEFAULT_STORAGE_PARAM(RsGxsMessageId),
	        std::string& errorMessage = RS_DEFAULT_STORAGE_PARAM(std::string)
	        ) = 0;

	/**
	 * @brief Publish a new version of an existing event/task. Old versions
	 * are kept by GXS, the new one supersedes them. Blocking API.
	 * @jsonapi{development}
	 * @param[in] calendarId Id of the calendar containing the event
	 * @param[in] origMsgId Id of the original (first) version of the event
	 * @param[in] icsData New iCalendar payload
	 * @param[in] authorId Optional id of the author
	 * @param[out] msgId Optional storage for the id of the new version,
	 *	meaningful only on success
	 * @param[out] errorMessage Optional storage for error message,
	 *	meaningful only on failure
	 * @return false on error, true otherwise
	 */
	virtual bool updateCalendarIcs(
	        const RsGxsGroupId& calendarId,
	        const RsGxsMessageId& origMsgId,
	        const std::string& icsData,
	        const RsGxsId& authorId = RsGxsId(),
	        RsGxsMessageId& msgId = RS_DEFAULT_STORAGE_PARAM(RsGxsMessageId),
	        std::string& errorMessage = RS_DEFAULT_STORAGE_PARAM(std::string)
	        ) = 0;

	/**
	 * @brief Get calendars summaries list. Blocking API.
	 * @jsonapi{development}
	 * @param[out] calendars list where to store the calendars summaries
	 * @return false if something failed, true otherwise
	 */
	virtual bool getCalendarsSummaries(std::list<RsGroupMetaData>& calendars) = 0;

	/**
	 * @brief Get calendars information (metadata + description).
	 * Blocking API.
	 * @jsonapi{development}
	 * @param[in] calendarIds ids of the calendars of which to get the info.
	 *	If empty, information about all known calendars is returned.
	 * @param[out] calendarsInfo storage for the calendars information
	 * @return false if something failed, true otherwise
	 */
	virtual bool getCalendarsInfo(
	        const std::list<RsGxsGroupId>& calendarIds,
	        std::vector<RsGxsCalendarGroup>& calendarsInfo ) = 0;

	/**
	 * @brief Get all events/tasks (with iCalendar data) of a calendar.
	 * Blocking API.
	 * @jsonapi{development}
	 * @param[in] calendarId id of the calendar of which the content is
	 *	requested
	 * @param[out] messages storage for the calendar messages
	 * @return false if something failed, true otherwise
	 */
	virtual bool getCalendarContent(
	        const RsGxsGroupId& calendarId,
	        std::vector<RsGxsCalendarMessage>& messages
	        ) = 0;

	/**
	 * @brief Get message metadata of a calendar (without the iCalendar
	 * payload). Useful to list events cheaply. Blocking API.
	 * @jsonapi{development}
	 * @param[in] calendarId id of the calendar
	 * @param[out] msgMetas storage for the messages metadata
	 * @return false if something failed, true otherwise
	 */
	virtual bool getCalendarMsgMetaData(
	        const RsGxsGroupId& calendarId,
	        std::vector<RsMsgMetaData>& msgMetas ) = 0;

	/**
	 * @brief Mark an event/task as read or unread. Blocking API.
	 * @jsonapi{development}
	 * @param[in] msgId (calendar id, message id) pair of the event
	 * @param[in] read true to mark as read, false to mark as unread
	 * @return false on error, true otherwise
	 */
	virtual bool markCalendarEventRead(
	        const RsGxsGrpMsgIdPair& msgId, bool read ) = 0;
};
