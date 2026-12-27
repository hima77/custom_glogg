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


#ifndef KEYWORDPANEL_H
#define KEYWORDPANEL_H

#include <QDateTime>
#include <QWidget>

#include "keywordhighlighter.h"
#include "keywordlist.h"

class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

// List of the keywords of the user. The list is read from a file, can be modified
// and saved, and the keywords which are checked can be searched in the log.
class KeywordPanel : public QWidget
{
  Q_OBJECT

  public:
    // Each keyword makes the search slower
    static const int MAX_CHECKED = 20;

    explicit KeywordPanel( QWidget* parent = nullptr );

    // Ask what to do with the changes not saved, if any. Return false if the
    // user wants to keep on editing them.
    bool confirmClose();

    // Return false, and leave the list as it is, if the file cannot be read.
    bool loadFile( const QString& file_name );

    // Add these keywords at the end and select them, except those already in the list.
    // The file is not saved. Return the number of keywords added.
    int addKeywords( const QList<Keyword>& keywords );

  public slots:
    void showMessage( const QString& message );
    void showError( const QString& message );

  signals:
    // The user wants to search this regular expression, made of the keywords
    void searchRequested( const QString& pattern,
            const QList<SearchedKeyword>& keywords );
    // The keyword must have this color in the results
    void colorChanged( const QString& pattern, const QColor& color );

  private slots:
    void load();
    void save();
    void search();
    void addKeyword();
    void removeSelected();
    void chooseColor();
    void resetColor();
    void itemEdited( QTreeWidgetItem* item );

  private:
    void appendItem( const Keyword& keyword );
    void updateItem( QTreeWidgetItem* item );
    // Color chosen by the user, or given when the item is checked. Invalid if none.
    static QColor itemColor( const QTreeWidgetItem* item );
    // Give a color to the item if it needs one, and show it before its comment
    void updateColor( QTreeWidgetItem* item );
    // Null, with a message, if there is none
    QTreeWidgetItem* currentKeyword();
    // An invalid color comes back to the default. The keywords become modified.
    void changeColor( QTreeWidgetItem* item, const QColor& color );
    void setModified( bool modified );
    QList<QTreeWidgetItem*> checkedItems() const;
    // Return false if the file has not been saved
    bool saveAs();
    bool writeFile( const QString& file_name );

    QLabel* fileLabel_;
    QTreeWidget* tree_;
    QLineEdit* commentEdit_;
    QLineEdit* patternEdit_;
    QLabel* statusLabel_;

    QString fileName_;
    // When the file was read or written, to detect the changes made by others
    QDateTime fileTime_;
    // Format of the file (the keywords are in the tree)
    KeywordFile format_;
    bool modified_ = false;
};

#endif
