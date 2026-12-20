## ------------------------------------------------------------------------- ##
 # src/retroshare/CMakeLists.txt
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

include(CDefine)

set(version_default DEFAULT "version not available")
string(REGEX REPLACE "^\\*" "" version_public ${PROJECT_VERSION})

set(version_numeric 0)
set(version_numeric2 0)
foreach(comp MAJOR MINOR PATCH TWEAK)
	math(EXPR version_numeric  "${version_numeric} * 100")
	math(EXPR version_numeric2 "${version_numeric2} << 8")
	if(PROJECT_VERSION_${comp})
		math(EXPR version_numeric
			"${version_numeric}  + ${PROJECT_VERSION_${comp}}"
		)
		math(EXPR version_numeric2
			"${version_numeric2} + ${PROJECT_VERSION_${comp}}"
		)
	endif()
endforeach()


cdefine(RS_VERSION ${PROJECT_VERSION} STRING ${version_default})
cdefine(RS_VERSION_FULL ${PROJECT_VERSION_FULL} STRING ${version_default})
cdefine(RS_VERSION_PUBLIC ${version_public} STRING ${version_default})
cdefine(RS_VERSION_MAJOR ${PROJECT_VERSION_MAJOR} VALID_0)
cdefine(RS_VERSION_MINOR ${PROJECT_VERSION_MINOR} VALID_0)
cdefine(RS_VERSION_PATCH ${PROJECT_VERSION_PATCH} VALID_0)
cdefine(RS_VERSION_TWEAK ${PROJECT_VERSION_TWEAK} VALID_0)
cdefine(RS_VERSION_NUMERIC ${version_numeric} VALID_0)

configure_file(rsversion.h.in rsversion-cmake.h)

target_sources(${PROJECT_NAME}
	${PUBLIC_FILESET_HEADERS_FILES}
	${CMAKE_CURRENT_SOURCE_DIR}/rsversion.h
	${CMAKE_CURRENT_BINARY_DIR}/rsversion-cmake.h
)
