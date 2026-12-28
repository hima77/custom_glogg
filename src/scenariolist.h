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
    // Topic of the repetitions it is recommended for, empty if it is always displayed
    QString module;
};

// The scenarios are read from a text file next to the executable.
// There is one scenario per line: name|description
// Those after a line [module] are recommended for this module.
namespace ScenarioList {

QString fileName();

// Read the file, the list is empty if there is none.
QList<Scenario> load();

// Parse the content of the file. Invalid lines are ignored.
// Both UTF-8 (with or without BOM) and CP949 are supported.
QList<Scenario> parse( const QByteArray& content );

// Scenarios to recommend for a module: those of the file for this module, or the built-in
// ones if there is none. Those already displayed for all the modules are left out.
// The events of a module, to look for with keywords, are in the module eventsOf( module ).
QString eventsOf( const QString& module );
QList<Scenario> recommended( const QString& module, const QList<Scenario>& from_file );

}

#endif
