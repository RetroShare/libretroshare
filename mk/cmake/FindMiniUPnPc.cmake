## ------------------------------------------------------------------------- ##
 # mk/cmake/FindMiniUPnPc.cmake
 # This file is part of libRetroShare.
 #
 # Copyright (C) 2026      David Bears <dbear4q@gmail.com>
 #
 # SPDX-License-Identifier: AGPL-3.0-or-later
 #
 # This program is free software: you can redistribute it and/or modify
 # it under the terms of the GNU Affero General Public License as
 # published by the Free Software Foundation, either version 3 of the
 # License, or (at your option) any later version.
 #
 # This program is distributed in the hope that it will be useful,
 # but WITHOUT ANY WARRANTY; without even the implied warranty of
 # MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 # GNU Affero General Public License for more details.
 #
 # You should have received a copy of the GNU Affero General Public License
 # along with this program.  If not, see <https://www.gnu.org/licenses/>.
## ------------------------------------------------------------------------- ##

# 3.7 : if(VERSION_GREATER_EQUAL)
# 3.7 : pkg_check_modules(IMPORTED_TARGET)
# 3.9 : string(REGEX MATCH) ... CMAKE_MATCH_<n>
# 3.11: add_library(ALIAS <IMPORTED GLOBAL>)
# 3.13: pkg_check_modules(GLOBAL)
cmake_minimum_required(VERSION 3.13...4.4)

if(MiniUPnPc_FOUND)
	# If previously found through system introspection, *_FOUND=TRUE would confuse
	# this script into thinking pkg_check_modules found something.
	return()
endif()

# HANDLE_VERSION_RANGE needs 3.19, and nothing here passes a version range.
unset(HANDLE_VERSION_RANGE)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
	set(HANDLE_VERSION_RANGE HANDLE_VERSION_RANGE)
endif()

find_package(PkgConfig)
include(FindPackageHandleStandardArgs)

if(PkgConfig_FOUND)
	# GLOBAL so the ALIAS below is legal before 3.18.
	pkg_check_modules(MiniUPnPc IMPORTED_TARGET GLOBAL miniupnpc)
endif()

if(MiniUPnPc_FOUND)
	find_package_handle_standard_args(MiniUPnPc
		REQUIRED_VARS MiniUPnPc_FOUND
		VERSION_VAR MiniUPnPc_VERSION
		${HANDLE_VERSION_RANGE}
	)

	if(MiniUPnPc_FOUND AND NOT TARGET miniupnpc::miniupnpc)
		add_library(miniupnpc::miniupnpc ALIAS PkgConfig::MiniUPnPc)
	endif()

	return()
endif()


# fallback to system introspection

find_library(MiniUPnPc_LIBRARY NAMES miniupnpc)
find_path(MiniUPnPc_INCLUDE NAMES miniupnpc/miniupnpc.h)

if(MiniUPnPc_INCLUDE)
	file(READ ${MiniUPnPc_INCLUDE}/miniupnpc/miniupnpc.h MiniUPnPc_miniupnpc.h)
	string(REGEX MATCH
		"#define MINIUPNPC_VERSION[ \t]+\"([^\"]*)\""
		MiniUPnPc_version_line
		"${MiniUPnPc_miniupnpc.h}"
	)
	set(MiniUPnPc_VERSION ${CMAKE_MATCH_1})
	unset(MiniUPnPc_miniupnpc.h)
	unset(MiniUPnPc_version_line)
endif()

find_package_handle_standard_args(MiniUPnPc
	REQUIRED_VARS MiniUPnPc_LIBRARY MiniUPnPc_INCLUDE
	VERSION_VAR MiniUPnPc_VERSION
	${HANDLE_VERSION_RANGE}
)

if(MiniUPnPc_FOUND AND NOT TARGET miniupnpc::miniupnpc)
	add_library(miniupnpc::miniupnpc UNKNOWN IMPORTED)
	set_target_properties(miniupnpc::miniupnpc PROPERTIES
		IMPORTED_LOCATION ${MiniUPnPc_LIBRARY}
		INTERFACE_INCLUDE_DIRECTORIES ${MiniUPnPc_INCLUDE}
	)
endif()
