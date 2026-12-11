## ------------------------------------------------------------------------- ##
 # mk/cmake/FindSQLCipher.cmake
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
# 3.11: add_library(ALIAS <IMPORTED GLOBAL>)
# 3.13: pkg_check_modules(GLOBAL)
cmake_minimum_required(VERSION 3.13...4.4)

if(SQLCipher_FOUND)
	# If previously found through system introspection, *_FOUND=TRUE would confuse
	# this script into thinking pkg_check_modules found something.
	return()
endif()

find_package(PkgConfig)
include(FindPackageHandleStandardArgs)

unset(HANDLE_VERSION_RANGE)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
	set(HANDLE_VERSION_RANGE HANDLE_VERSION_RANGE)
endif()

if(PkgConfig_FOUND)
	# GLOBAL so the ALIAS below is legal before 3.18.
	pkg_check_modules(SQLCipher IMPORTED_TARGET GLOBAL sqlcipher)
endif()

if(SQLCipher_FOUND)
	find_package_handle_standard_args(SQLCipher
		REQUIRED_VARS SQLCipher_FOUND
		VERSION_VAR SQLCipher_VERSION
		${HANDLE_VERSION_RANGE}
	)

	if(SQLCipher_FOUND AND NOT TARGET SQLCipher::SQLCipher)
		add_library(SQLCipher::SQLCipher ALIAS PkgConfig::SQLCipher)
	endif()

	return()
endif()


# fallback to system introspection

find_library(SQLCipher_LIBRARY NAMES sqlcipher)
find_path(SQLCipher_INCLUDE NAMES sqlcipher/sqlite3.h)

if(SQLCipher_INCLUDE)
	set(SQLCipher_INCLUDE ${SQLCipher_INCLUDE}/sqlcipher)

	file(READ ${SQLCipher_INCLUDE}/sqlite3.h SQLCipher_sqlite3.h)
	string(REGEX MATCH
		"#define SQLITE_VERSION[ \t]+\"([^\"]*)\""
		SQLCipher_version_line
		"${SQLCipher_sqlite3.h}"
	)
	set(SQLCipher_VERSION ${CMAKE_MATCH_1})
endif()

find_package_handle_standard_args(SQLCipher
	REQUIRED_VARS SQLCipher_LIBRARY SQLCipher_INCLUDE
	VERSION_VAR SQLCipher_VERSION
	${HANDLE_VERSION_RANGE}
)

if(SQLCipher_FOUND AND NOT TARGET SQLCipher::SQLCipher)
	add_library(SQLCipher::SQLCipher UNKNOWN IMPORTED)
	set_target_properties(SQLCipher::SQLCipher PROPERTIES
		IMPORTED_LOCATION ${SQLCipher_LIBRARY}
		INTERFACE_INCLUDE_DIRECTORIES ${SQLCipher_INCLUDE}
	)
endif()
