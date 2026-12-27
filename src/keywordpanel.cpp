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


#include "keywordpanel.h"

#include <QAction>
#include <QColorDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "configuration.h"
#include "persistentinfo.h"

namespace {
    enum Column { COMMENT, PATTERN };
    // Last valid text of the column, to come back to it
    const int TEXT_ROLE = Qt::UserRole;
    // Line of the file which is not a keyword
    const int OTHER_LINE_ROLE = Qt::UserRole + 1;
    // Color given to the keyword, only while it is checked
    const int COLOR_ROLE = Qt::UserRole + 2;
    const int CHOSEN_COLOR_ROLE = Qt::UserRole + 3;

    // Default colors of the keywords, readable with a black text. There is neither yellow
    // nor red, already used by QuickFind and for the matches.
    const QColor COLORS[KeywordPanel::MAX_CHECKED] = {
        QColor( 0x7c, 0xc4, 0xff ), QColor( 0x86, 0xdc, 0x86 ), QColor( 0xff, 0xb0, 0x5c ),
        QColor( 0xff, 0x9c, 0xd0 ), QColor( 0xc4, 0xa6, 0xff ),
        QColor( 0x5f, 0xe0, 0xd8 ), QColor( 0xb8, 0xe0, 0x4a ), QColor( 0xd8, 0xc4, 0x8a ),
        QColor( 0x9f, 0xb0, 0xff ), QColor( 0xe5, 0x8c, 0xf0 ), QColor( 0xc0, 0xc0, 0xc0 ),
        QColor( 0xff, 0xc4, 0xb0 ), QColor( 0x4a, 0xa8, 0xc8 ), QColor( 0xc8, 0x9a, 0x6a ),
        QColor( 0xb0, 0x90, 0xa8 ), QColor( 0xb4, 0xf5, 0xd0 ), QColor( 0xdc, 0xd0, 0xff ),
        QColor( 0x8f, 0xa8, 0xb8 ), QColor( 0x9c, 0xac, 0x58 ), QColor( 0x58, 0xb8, 0x90 ),
    };

    // A log opened by mistake could be huge
    const qint64 MAX_FILE_SIZE = 10 * 1024 * 1024;

    QPushButton* createButton( const char* name, const QString& text )
    {
        auto button = new QPushButton( text );
        button->setObjectName( name );
        return button;
    }
}

KeywordPanel::KeywordPanel( QWidget* parent ) : QWidget( parent )
{
    auto load_button = createButton( "keywordLoad", tr( "Load..." ) );
    auto save_button = createButton( "keywordSave", tr( "Save" ) );
    auto search_button = createButton( "keywordSearch", tr( "Search" ) );
    search_button->setToolTip( tr( "Search the checked keywords in the current log" ) );

    fileLabel_ = new QLabel;
    fileLabel_->setObjectName( "keywordFile" );
    // (a long name must not make the panel wider)
    fileLabel_->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Preferred );

    tree_ = new QTreeWidget;
    tree_->setObjectName( "keywordTree" );
    tree_->setRootIsDecorated( false );
    tree_->setUniformRowHeights( true );
    tree_->setAlternatingRowColors( true );
    tree_->setSelectionMode( QAbstractItemView::ExtendedSelection );
    tree_->setHeaderLabels( { tr( "Comment" ), tr( "Keyword" ) } );
    tree_->header()->resizeSection( COMMENT, 130 );

    auto remove_action = new QAction( tr( "Delete" ), this );
    remove_action->setShortcut( QKeySequence::Delete );
    remove_action->setShortcutContext( Qt::WidgetShortcut );
    auto color_action = new QAction( tr( "Color..." ), this );
    auto reset_action = new QAction( tr( "Default color" ), this );
    tree_->addActions( { color_action, reset_action, remove_action } );
    tree_->setContextMenuPolicy( Qt::ActionsContextMenu );

    commentEdit_ = new QLineEdit;
    commentEdit_->setObjectName( "keywordComment" );
    commentEdit_->setPlaceholderText( tr( "Comment" ) );
    patternEdit_ = new QLineEdit;
    patternEdit_->setObjectName( "keywordPattern" );
    patternEdit_->setPlaceholderText( tr( "Keyword (regular expression)" ) );
    auto add_button = createButton( "keywordAdd", tr( "Add" ) );
    auto remove_button = createButton( "keywordDelete", tr( "Delete" ) );
    auto color_button = createButton( "keywordColor", tr( "Color..." ) );
    color_button->setToolTip( tr( "Change the color of the selected keyword in the results" ) );

    statusLabel_ = new QLabel;
    statusLabel_->setObjectName( "keywordStatus" );
    statusLabel_->setTextFormat( Qt::PlainText );
    statusLabel_->setWordWrap( true );

    auto file_layout = new QHBoxLayout;
    file_layout->addWidget( load_button );
    file_layout->addWidget( save_button );
    file_layout->addWidget( search_button );
    auto edit_layout = new QHBoxLayout;
    edit_layout->addWidget( add_button );
    edit_layout->addWidget( remove_button );
    edit_layout->addWidget( color_button );

    auto layout = new QVBoxLayout;
    layout->setContentsMargins( 4, 2, 4, 4 );
    layout->addLayout( file_layout );
    layout->addWidget( fileLabel_ );
    layout->addWidget( tree_, 1 );
    layout->addWidget( commentEdit_ );
    layout->addWidget( patternEdit_ );
    layout->addLayout( edit_layout );
    layout->addWidget( statusLabel_ );
    setLayout( layout );

    connect( load_button, SIGNAL( clicked() ), this, SLOT( load() ) );
    connect( save_button, SIGNAL( clicked() ), this, SLOT( save() ) );
    connect( search_button, SIGNAL( clicked() ), this, SLOT( search() ) );
    connect( add_button, SIGNAL( clicked() ), this, SLOT( addKeyword() ) );
    connect( commentEdit_, SIGNAL( returnPressed() ), patternEdit_, SLOT( setFocus() ) );
    connect( patternEdit_, SIGNAL( returnPressed() ), this, SLOT( addKeyword() ) );
    connect( remove_button, SIGNAL( clicked() ), this, SLOT( removeSelected() ) );
    connect( remove_action, SIGNAL( triggered() ), this, SLOT( removeSelected() ) );
    connect( color_button, SIGNAL( clicked() ), this, SLOT( chooseColor() ) );
    connect( color_action, SIGNAL( triggered() ), this, SLOT( chooseColor() ) );
    connect( reset_action, SIGNAL( triggered() ), this, SLOT( resetColor() ) );
    connect( tree_, SIGNAL( itemChanged( QTreeWidgetItem*, int ) ),
            this, SLOT( itemEdited( QTreeWidgetItem* ) ) );

    setModified( false );
}

void KeywordPanel::showMessage( const QString& message )
{
    statusLabel_->setStyleSheet( QString() );
    statusLabel_->setText( message );
}

void KeywordPanel::showError( const QString& message )
{
    statusLabel_->setStyleSheet( "color: #c02020;" );
    statusLabel_->setText( message );
}

//
// Files
//

void KeywordPanel::load()
{
    if ( !confirmClose() )
        return;

    const QString file_name = QFileDialog::getOpenFileName( this,
            tr( "Load keywords" ), fileName_.isEmpty() ?
                Persistent<Configuration>( "settings" )->keywordFile() : fileName_,
            tr( "Text files (*.txt);;All files (*)" ) );
    if ( !file_name.isEmpty() )
        loadFile( file_name );
}

bool KeywordPanel::loadFile( const QString& file_name )
{
    const QString name = QFileInfo( file_name ).fileName();
    QFile file( file_name );
    KeywordFile content;
    QString error;
    if ( !file.open( QIODevice::ReadOnly ) )
        error = file.errorString();
    else if ( file.size() > MAX_FILE_SIZE )
        error = tr( "the file is too big" );
    else
        KeywordList::parse( file.readAll(), &content, &error );
    if ( !error.isEmpty() ) {
        showError( tr( "Cannot load %1: %2" ).arg( name, error ) );
        return false;
    }

    tree_->clear();
    int nb_keywords = 0;
    int nb_invalid = 0;
    for ( const Keyword& keyword : content.keywords ) {
        appendItem( keyword );
        if ( !keyword.pattern.isEmpty() ) {
            ++nb_keywords;
            if ( !KeywordList::patternError( keyword.pattern ).isEmpty() )
                ++nb_invalid;
        }
    }

    format_ = content;
    format_.keywords.clear();
    fileName_ = QFileInfo( file_name ).absoluteFilePath();
    fileTime_ = QFileInfo( file_name ).lastModified();
    Persistent<Configuration>( "settings" )->setKeywordFile( fileName_ );
    setModified( false );

    if ( nb_invalid > 0 )
        showError( tr( "%1 keywords loaded, %2 are not valid regular expressions (in red)" )
                .arg( nb_keywords ).arg( nb_invalid ) );
    else
        showMessage( tr( "%1 keywords loaded" ).arg( nb_keywords ) );
    return true;
}

void KeywordPanel::save()
{
    if ( fileName_.isEmpty() ) {
        saveAs();
        return;
    }

    QMessageBox box( QMessageBox::Question, tr( "Save keywords" ),
            tr( "Save the keywords to this file?" ) + "\n\n" + fileName_,
            QMessageBox::NoButton, this );
    if ( QFileInfo( fileName_ ).lastModified() != fileTime_ )
        box.setInformativeText( tr( "The file was changed by another program since "
                    "it was loaded: these changes will be lost." ) );
    auto save_button = box.addButton( tr( "Save" ), QMessageBox::AcceptRole );
    auto save_as_button = box.addButton( tr( "Save as..." ), QMessageBox::ActionRole );
    box.addButton( QMessageBox::Cancel );
    box.setDefaultButton( save_button );
    box.exec();

    if ( box.clickedButton() == save_button )
        writeFile( fileName_ );
    else if ( box.clickedButton() == save_as_button )
        saveAs();
}

bool KeywordPanel::saveAs()
{
    // (asks before overwriting a file)
    const QString file_name = QFileDialog::getSaveFileName( this,
            tr( "Save keywords" ), fileName_.isEmpty() ? QString( "keywords.txt" ) : fileName_,
            tr( "Text files (*.txt);;All files (*)" ) );
    return !file_name.isEmpty() && writeFile( file_name );
}

bool KeywordPanel::writeFile( const QString& file_name )
{
    KeywordFile content = format_;
    for ( int i = 0; i < tree_->topLevelItemCount(); ++i ) {
        const QTreeWidgetItem* item = tree_->topLevelItem( i );
        content.keywords << Keyword{ item->text( COMMENT ), item->text( PATTERN ),
            item->data( COMMENT, CHOSEN_COLOR_ROLE ).value<QColor>(),
            item->data( COMMENT, OTHER_LINE_ROLE ).toString() };
    }

    // The file is only replaced if everything has been written
    QSaveFile file( file_name );
    if ( !file.open( QIODevice::WriteOnly )
            || file.write( KeywordList::serialize( content ) ) < 0
            || !file.commit() ) {
        const QString error =
            tr( "Cannot save %1: %2" ).arg( file_name, file.errorString() );
        showError( error );
        QMessageBox::warning( this, tr( "Save keywords" ), error );
        return false;
    }

    fileName_ = QFileInfo( file_name ).absoluteFilePath();
    fileTime_ = QFileInfo( file_name ).lastModified();
    Persistent<Configuration>( "settings" )->setKeywordFile( fileName_ );
    setModified( false );
    showMessage( tr( "Saved" ) );
    return true;
}

bool KeywordPanel::confirmClose()
{
    if ( !modified_ )
        return true;

    const auto answer = QMessageBox::question( this, tr( "Keywords" ),
            tr( "The keywords have been modified. Save them?" )
                + ( fileName_.isEmpty() ? QString() : "\n\n" + fileName_ ),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save );
    if ( answer == QMessageBox::Save )
        return fileName_.isEmpty() ? saveAs() : writeFile( fileName_ );
    return answer == QMessageBox::Discard;
}

void KeywordPanel::setModified( bool modified )
{
    modified_ = modified;
    fileLabel_->setText( ( fileName_.isEmpty() ? tr( "(new list)" ) :
                QFileInfo( fileName_ ).fileName() ) + ( modified ? " *" : "" ) );
    fileLabel_->setToolTip( fileName_ );
}

//
// List
//

void KeywordPanel::appendItem( const Keyword& keyword )
{
    const QSignalBlocker blocker( tree_ );
    auto item = new QTreeWidgetItem( tree_, { keyword.comment, keyword.pattern } );
    if ( keyword.pattern.isEmpty() ) {
        item->setData( COMMENT, OTHER_LINE_ROLE, keyword.otherLine );
        item->setHidden( true );
        return;
    }

    item->setFlags( item->flags() | Qt::ItemIsEditable | Qt::ItemIsUserCheckable );
    item->setCheckState( COMMENT, Qt::Unchecked );
    if ( keyword.color.isValid() )
        item->setData( COMMENT, CHOSEN_COLOR_ROLE, keyword.color );
    updateItem( item );
    updateColor( item );
}

void KeywordPanel::updateItem( QTreeWidgetItem* item )
{
    const QSignalBlocker blocker( tree_ );
    const QString error = KeywordList::patternError( item->text( PATTERN ) );
    for ( int column : { COMMENT, PATTERN } ) {
        item->setData( column, TEXT_ROLE, item->text( column ) );
        item->setToolTip( column, item->text( column ) );
    }
    if ( !error.isEmpty() )
        item->setToolTip( PATTERN, error );
    item->setData( PATTERN, Qt::ForegroundRole,
            error.isEmpty() ? QVariant() : QVariant( QBrush( QColor( 0xc0, 0x20, 0x20 ) ) ) );
}

QColor KeywordPanel::itemColor( const QTreeWidgetItem* item )
{
    const QColor chosen = item->data( COMMENT, CHOSEN_COLOR_ROLE ).value<QColor>();
    return chosen.isValid() ? chosen : item->data( COMMENT, COLOR_ROLE ).value<QColor>();
}

void KeywordPanel::updateColor( QTreeWidgetItem* item )
{
    const QSignalBlocker blocker( tree_ );
    if ( item->checkState( COMMENT ) != Qt::Checked ) {
        item->setData( COMMENT, COLOR_ROLE, QVariant() );
    }
    else if ( !itemColor( item ).isValid() ) {
        // The other keywords keep their color
        QList<QColor> used;
        for ( const QTreeWidgetItem* other : checkedItems() )
            used << itemColor( other );
        int index = 0;
        while ( index < MAX_CHECKED - 1 && used.contains( COLORS[index] ) )
            ++index;
        item->setData( COMMENT, COLOR_ROLE, COLORS[index] );
    }

    // (not a background: it would be hidden by the selection)
    const QColor color = itemColor( item );
    QIcon icon;
    if ( color.isValid() ) {
        QPixmap pixmap( 16, 16 );
        pixmap.fill( color );
        // (the same when the item is selected)
        icon.addPixmap( pixmap, QIcon::Normal );
        icon.addPixmap( pixmap, QIcon::Selected );
    }
    item->setIcon( COMMENT, icon );
}

QTreeWidgetItem* KeywordPanel::currentKeyword()
{
    QTreeWidgetItem* item = tree_->currentItem();
    if ( item && item->isSelected() && !item->isHidden() )
        return item;
    showMessage( tr( "Select a keyword to change its color" ) );
    return nullptr;
}

void KeywordPanel::chooseColor()
{
    QTreeWidgetItem* item = currentKeyword();
    if ( !item )
        return;
    const QColor current = itemColor( item );
    const QColor color = QColorDialog::getColor(
            current.isValid() ? current : COLORS[0], this, tr( "Color of the keyword" ) );
    if ( color.isValid() )
        changeColor( item, color );
}

void KeywordPanel::resetColor()
{
    if ( QTreeWidgetItem* item = currentKeyword() )
        changeColor( item, QColor() );
}

void KeywordPanel::changeColor( QTreeWidgetItem* item, const QColor& color )
{
    const QString pattern = item->text( PATTERN );
    {
        const QSignalBlocker blocker( tree_ );
        item->setData( COMMENT, CHOSEN_COLOR_ROLE,
                color.isValid() ? QVariant( color ) : QVariant() );
        // (another keyword might have taken the default color since)
        item->setData( COMMENT, COLOR_ROLE, QVariant() );
    }
    updateColor( item );
    setModified( true );
    showMessage( QString() );
    // (there is no default color if it is not checked)
    if ( itemColor( item ).isValid() )
        emit colorChanged( pattern, itemColor( item ) );
}

void KeywordPanel::itemEdited( QTreeWidgetItem* item )
{
    const QSignalBlocker blocker( tree_ );
    const QString comment = item->text( COMMENT );
    QString pattern = item->text( PATTERN );
    // The color can be typed as in the file
    const QColor color = KeywordList::takeColor( &pattern );
    if ( color.isValid() )
        item->setText( PATTERN, pattern );
    const bool pattern_changed = ( pattern != item->data( PATTERN, TEXT_ROLE ).toString() );

    if ( pattern_changed || color.isValid() || comment != item->data( COMMENT, TEXT_ROLE ).toString() ) {
        QString error = KeywordList::formatError( comment, pattern );
        if ( error.isEmpty() && pattern_changed )
            error = KeywordList::patternError( pattern );
        if ( !error.isEmpty() ) {
            for ( int column : { COMMENT, PATTERN } )
                item->setText( column, item->data( column, TEXT_ROLE ).toString() );
            showError( tr( "Not changed. %1" ).arg( error ) );
            return;
        }
        updateItem( item );
        setModified( true );
        showMessage( QString() );
        if ( color.isValid() )
            changeColor( item, color );
        return;
    }

    if ( item->checkState( COMMENT ) != Qt::Checked ) {
        updateColor( item );
        showMessage( QString() );
        return;
    }
    const QString error = KeywordList::patternError( pattern );
    if ( !error.isEmpty() || checkedItems().size() > MAX_CHECKED ) {
        item->setCheckState( COMMENT, Qt::Unchecked );
        showError( !error.isEmpty() ? error :
                tr( "At most %1 keywords can be checked" ).arg( MAX_CHECKED ) );
        return;
    }
    updateColor( item );
    showMessage( QString() );
}

QList<QTreeWidgetItem*> KeywordPanel::checkedItems() const
{
    QList<QTreeWidgetItem*> items;
    for ( int i = 0; i < tree_->topLevelItemCount(); ++i ) {
        // (lines which are not keywords have no check state)
        if ( tree_->topLevelItem( i )->checkState( COMMENT ) == Qt::Checked )
            items << tree_->topLevelItem( i );
    }
    return items;
}

void KeywordPanel::addKeyword()
{
    const QString comment = commentEdit_->text();
    QString pattern = patternEdit_->text();
    // The color can be typed as in the file
    const QColor color = KeywordList::takeColor( &pattern );
    QString error = KeywordList::formatError( comment, pattern );
    if ( error.isEmpty() )
        error = KeywordList::patternError( pattern );
    if ( !error.isEmpty() ) {
        showError( error );
        return;
    }

    appendItem( { comment, pattern, color, QString() } );
    auto item = tree_->topLevelItem( tree_->topLevelItemCount() - 1 );
    tree_->setCurrentItem( item );
    tree_->scrollToItem( item );
    commentEdit_->clear();
    patternEdit_->clear();
    commentEdit_->setFocus();
    setModified( true );
    showMessage( tr( "Added" ) );
}

int KeywordPanel::addKeywords( const QList<Keyword>& keywords )
{
    QStringList patterns;
    for ( int i = 0; i < tree_->topLevelItemCount(); ++i )
        patterns << tree_->topLevelItem( i )->text( PATTERN );

    int nb_added = 0;
    for ( const Keyword& keyword : keywords ) {
        if ( patterns.contains( keyword.pattern ) )
            continue;
        patterns << keyword.pattern;
        appendItem( keyword );
        auto item = tree_->topLevelItem( tree_->topLevelItemCount() - 1 );
        if ( nb_added++ == 0 ) {
            tree_->setCurrentItem( item );
            tree_->scrollToItem( item, QAbstractItemView::PositionAtTop );
        }
        item->setSelected( true );
    }

    if ( nb_added > 0 )
        setModified( true );
    const int nb_known = keywords.size() - nb_added;
    showMessage( tr( "%1 keywords added" ).arg( nb_added )
            + ( nb_known == 0 ? QString() : tr( ", %1 already in the list" ).arg( nb_known ) ) );
    return nb_added;
}

void KeywordPanel::removeSelected()
{
    const auto items = tree_->selectedItems();
    int nb_removed = 0;
    for ( QTreeWidgetItem* item : items ) {
        // (never remove what the user does not see)
        if ( !item->isHidden() ) {
            delete item;
            ++nb_removed;
        }
    }
    if ( nb_removed == 0 ) {
        showMessage( tr( "Select the keywords to delete" ) );
        return;
    }
    setModified( true );
    showMessage( tr( "%1 deleted" ).arg( nb_removed ) );
}

void KeywordPanel::search()
{
    QStringList patterns;
    QList<SearchedKeyword> keywords;
    for ( const QTreeWidgetItem* item : checkedItems() ) {
        patterns << item->text( PATTERN );
        keywords << SearchedKeyword{ item->text( PATTERN ),
            itemColor( item ) };
    }
    if ( patterns.isEmpty() ) {
        showError( tr( "Check the keywords to search first" ) );
        return;
    }

    // (each keyword is valid, but a few constructs cannot be combined)
    const QString pattern = KeywordList::searchPattern( patterns );
    const QString error = KeywordList::patternError( pattern );
    if ( !error.isEmpty() ) {
        showError( tr( "These keywords cannot be searched together. %1" ).arg( error ) );
        return;
    }

    showMessage( tr( "Last search: %1 keywords" ).arg( patterns.size() ) );
    emit searchRequested( pattern, keywords );
}
