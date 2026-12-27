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

#ifndef AICLI_H
#define AICLI_H

#include <QByteArray>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

// Knowledge about the external AI command line tools we can drive.
// Nothing here has any state or runs anything.
namespace AiCli {

enum class Provider {
    ClaudeCode = 0,
    Codex,
};

// What part of the log is given to the tool
enum class Context {
    None = 0,       // Only the prompt
    Selection,      // The text selected is added to the prompt
    File,           // The tool is allowed to read the log file
    Results,        // The search results are added to the prompt
    ResultsFile,    // The tool is allowed to read a file with the search results
};

// Name to display to the user
QString displayName( Provider provider );

// Name of the executable (without extension)
QString executableName( Provider provider );

// Look for the executable in the PATH, then in the usual install
// directories (a GUI application often has a shorter PATH than a shell).
// Returns an empty string if it is not found.
QString findExecutable( Provider provider );

// Environment to use to run the passed executable.
QProcessEnvironment environmentFor( const QString& executable );

// Models to suggest to the user. The user can use any other name.
QStringList suggestedModels( Provider provider );

// Extract the models listed in the cache maintained by Codex
QStringList parseCodexModels( const QByteArray& json );

// Arguments for a non interactive, read-only, run. The prompt is to be sent
// to the standard input. An empty model means the default of the tool.
QStringList runArguments( Provider provider, const QString& model,
        Context context, const QString& log_file );

// Build the full prompt. The selection can also be the search results, already
// formatted, and log_file the file containing them.
QString buildPrompt( const QString& user_prompt, Context context,
        const QString& log_file, const QString& selection );

// Read the JSON object of an answer, which can be surrounded by text or a code block.
// Return false and set the error if there is none.
bool parseJsonAnswer( const QString& answer, QJsonObject* object, QString* error );

// Longest selection sent (in characters)
extern const int MAX_SELECTION_LENGTH;

}

#endif
