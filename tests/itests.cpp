#include "gmock/gmock.h"

#include <QApplication>

#include "configuration.h"
#include "persistentinfo.h"

int main(int argc, char *argv[]) {
    QApplication a( argc, argv );
    // (nothing is read or saved)
    GetPersistentInfo().migrateAndInit();
    GetPersistentInfo().registerPersistable(
            std::make_shared<Configuration>(), QString( "settings" ) );
    ::testing::InitGoogleTest(&argc, argv);
    int iReturn = RUN_ALL_TESTS();

    // qDebug()<<"rcode:"<<iReturn;

    return a.exec();
}
