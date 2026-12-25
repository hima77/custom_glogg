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


#ifndef SCENARIOLIST_H
#define SCENARIOLIST_H

#include <QByteArray>
#include <QList>
#include <QString>

// A scenario that can be chosen by the user
struct Scenario {
    QString name;           // displayed in the list
    QString description;    // given to the AI
};

// The scenarios are read from a text file next to the executable.
// There is one scenario per line: name|description
namespace ScenarioList {

QString fileName();

// Read the file, the list is empty if there is none.
QList<Scenario> load();

// Parse the content of the file. Invalid lines are ignored.
// Both UTF-8 (with or without BOM) and CP949 are supported.
QList<Scenario> parse( const QByteArray& content );

}

#endif
