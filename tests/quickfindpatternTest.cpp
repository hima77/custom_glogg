#include "gmock/gmock.h"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>

#include "configuration.h"
#include "persistentinfo.h"
#include "quickfindmux.h"
#include "quickfindpattern.h"
#include "quickfindwidget.h"

using namespace testing;

// The QuickFind bar, connected as in the main window
class QuickFindTest : public Test {
  public:
    QuickFindTest() : pattern( std::make_shared<QuickFindPattern>() ), mux( pattern )
    {
        QObject::connect( &widget, SIGNAL( patternUpdated( const QString&, bool ) ),
                &mux, SLOT( setNewPattern( const QString&, bool ) ) );
        QObject::connect( &widget, SIGNAL( patternConfirmed( const QString&, bool ) ),
                &mux, SLOT( confirmPattern( const QString&, bool ) ) );
        QObject::connect( &mux, SIGNAL( patternChanged( const QString& ) ),
                &widget, SLOT( changeDisplayedPattern( const QString& ) ) );
        edit = widget.findChild<QLineEdit*>();
    }

    ~QuickFindTest() { config->setQuickfindRegexpType( FixedString ); }

    void type( const QString& text )
    {
        for ( const QChar& character : text ) {
            QKeyEvent event( QEvent::KeyPress, 0, Qt::NoModifier, QString( character ) );
            QApplication::sendEvent( edit, &event );
        }
    }

    std::shared_ptr<Configuration> config = Persistent<Configuration>( "settings" );
    std::shared_ptr<QuickFindPattern> pattern;
    QuickFindMux mux;
    QuickFindWidget widget;
    QLineEdit* edit;
};

TEST_F( QuickFindTest, FixedStringIsDisplayedAsTyped ) {
    config->setQuickfindRegexpType( FixedString );
    type( "a.b (c)*\\" );
    ASSERT_THAT( edit->text(), Eq( "a.b (c)*\\" ) );
    ASSERT_THAT( pattern->isLineMatching( "xa.b (c)*\\" ), Eq( true ) );
    ASSERT_THAT( pattern->isLineMatching( "xaxb (c)*\\" ), Eq( false ) );

    QKeyEvent enter( QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier );
    QApplication::sendEvent( edit, &enter );
    ASSERT_THAT( edit->text(), Eq( "a.b (c)*\\" ) );
}

TEST_F( QuickFindTest, TextCanBeInsertedInTheMiddle ) {
    config->setQuickfindRegexpType( FixedString );
    type( "ad" );
    edit->setCursorPosition( 1 );
    type( ".c" );
    ASSERT_THAT( edit->text(), Eq( "a.cd" ) );
}

TEST_F( QuickFindTest, RegexpIsStillARegexp ) {
    config->setQuickfindRegexpType( ExtendedRegexp );
    type( "a.b" );
    ASSERT_THAT( edit->text(), Eq( "a.b" ) );
    ASSERT_THAT( pattern->isLineMatching( "axb" ), Eq( true ) );
}

TEST_F( QuickFindTest, PatternFromTheLogIsDisplayedUnchanged ) {
    config->setQuickfindRegexpType( FixedString );
    pattern->changeSearchPattern( "10.0.0.1" );
    ASSERT_THAT( edit->text(), Eq( "10.0.0.1" ) );
}
