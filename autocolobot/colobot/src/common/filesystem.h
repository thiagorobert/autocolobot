/*
 * This file is part of the Colobot: Gold Edition source code
 * Copyright (C) 2001-2018, Daniel Roux, EPSITEC SA & TerranovaTeam
 * http://epsitec.ch; http://colobot.info; http://github.com/colobot
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://gnu.org/licenses
 */

/**
 * \file common/filesystem.h
 * \brief Autocolobot: one switch for the filesystem library (original: Boost.Filesystem everywhere).
 *
 * The web build (Emscripten) has no Boost.Filesystem library, only the Boost headers, so it uses
 * C++17 std::filesystem, which works on Emscripten's in-memory file system. Native builds keep
 * Boost.Filesystem, so they stay C++11. Both have the same API for what the engine uses
 * (path, exists, is_directory, create_directories, directory_iterator).
 */

#pragma once

#ifdef __EMSCRIPTEN__
#include <filesystem>
namespace colobotfs = std::filesystem;
#else
#include <boost/filesystem.hpp>
namespace colobotfs = boost::filesystem;
#endif
