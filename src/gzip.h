/*
 * This file is part of custom_glogg, which is based on glogg.
 *
 * glogg is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * glogg is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with glogg.  If not, see <http://www.gnu.org/licenses/>.
 */


#ifndef GZIP_H
#define GZIP_H

#include <QByteArray>

// Minimal decompression of gzip data, to avoid a dependency for the small log
// files found next to a dumpState.
//
// Returns false if the data are invalid, or bigger than max_size once
// decompressed.
bool gunzip( const QByteArray& data, int max_size, QByteArray* result );

#endif
