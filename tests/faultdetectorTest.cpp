#include <QDir>
#include <QFile>
#include <QStringList>
#include <QTemporaryDir>

#include "gmock/gmock.h"

#include "faultdetector.h"

using namespace testing;

namespace {
QList<Fault> detect( const QString& text, FaultDetector* detector = nullptr )
{
    FaultDetector local;
    FaultDetector& used = detector ? *detector : local;
    const QStringList lines = text.split( '\n' );
    for ( int i = 0; i < lines.size(); ++i )
        used.addLine( i, lines[i] );
    used.finish( LineClock() );
    return used.faults();
}

const char* const NULL_POINTER =
"[  100.000000] [3: kworker/3:1:  321] usb: something normal\n"
"[  100.100000] [3: kworker/3:1:  321] Unable to handle kernel NULL pointer dereference at virtual address 0000000000000018\n"
"[  100.100001] [3: kworker/3:1:  321] Mem abort info:\n"
"[  100.100002] [3: kworker/3:1:  321] Internal error: Oops: 96000005 [#1] PREEMPT SMP\n"
"[  100.100003] [3: kworker/3:1:  321] CPU: 3 PID: 321 Comm: kworker/3:1 Tainted: G        W  O      5.15.123-android13 #1\n"
"[  100.100004] [3: kworker/3:1:  321] Hardware name: Samsung Q5Q\n"
"[  100.100005] [3: kworker/3:1:  321] pc : dwc3_gadget_ep_queue+0x2c/0x1a0 [dwc3_msm]\n"
"[  100.100006] [3: kworker/3:1:  321] lr : usb_ep_queue+0x40/0x120\n"
"[  100.100007] [3: kworker/3:1:  321] Call trace:\n"
"[  100.100008] [3: kworker/3:1:  321]  dwc3_gadget_ep_queue+0x2c/0x1a0 [dwc3_msm]\n"
"[  100.100009] [3: kworker/3:1:  321]  usb_ep_queue+0x40/0x120\n"
"[  100.100010] [3: kworker/3:1:  321]  mtp_send_work+0x88/0x200 [usb_f_mtp]\n"
"[  100.100011] [3: kworker/3:1:  321]  process_one_work+0x1a0/0x400\n"
"[  100.100012] [3: kworker/3:1:  321] Code: f9400000 (f9400c01)\n"
"[  100.200000] [3: kworker/3:1:  321] Kernel panic - not syncing: Oops: Fatal exception\n"
"[  100.200001] [3: kworker/3:1:  321] SMP: stopping secondary CPUs\n";

QString detail( const Fault& fault, const QString& name )
{
    for ( const Fault::Detail& item : fault.details )
        if ( item.name.contains( name ) )
            return item.value;
    return QString();
}
}

TEST( FaultDetectorTest, PanicIsExplained ) {
    const auto faults = detect( NULL_POINTER );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_THAT( fault.kind, Eq( Fault::Panic ) );
    ASSERT_TRUE( fault.certain );
    // The line of the first error, not the one of the panic
    ASSERT_THAT( fault.line, Eq( 1 ) );
    ASSERT_THAT( fault.timeText(), Eq( QString( "[100.100000]" ) ) );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "dwc3_msm", "usb_f_mtp", "usb_ep" } ) );
    ASSERT_THAT( detail( fault, "(pc)" ), Eq( QString( "dwc3_gadget_ep_queue+0x2c/0x1a0 [dwc3_msm]" ) ) );
    ASSERT_THAT( detail( fault, "panic" ), Eq( QString( "Oops: Fatal exception" ) ) );
    ASSERT_THAT( fault.details[0].line, Eq( 14 ) );
    ASSERT_THAT( detail( fault, "CPU" ), Eq( QString( "3" ) ) );
    ASSERT_THAT( fault.stack.size(), Eq( 4 ) );
    const QString meaning = fault.meaning.join( "\n" );
    ASSERT_TRUE( meaning.contains( "NULL" ) );
    ASSERT_TRUE( meaning.contains( "0x18" ) );
    ASSERT_TRUE( meaning.contains( "dwc3_gadget_ep_queue" ) );
}

TEST( FaultDetectorTest, SamePanicInSeveralSectionsIsReportedOnce ) {
    const QString text = QString( "------ KERNEL LOG (dmesg) ------\n" ) + NULL_POINTER
        + "------ LAST KMSG (/proc/last_kmsg) ------\n" + NULL_POINTER;
    ASSERT_THAT( detect( text ).size(), Eq( 1 ) );
}

TEST( FaultDetectorTest, OopsWithoutPanicIsOnlySuspected ) {
    const QString text = NULL_POINTER;
    const auto faults = detect( text.left( text.indexOf( "[  100.200000]" ) ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
}

TEST( FaultDetectorTest, PoisonedAddressesAreExplained ) {
    const auto meaning = []( const char* address ) {
        return detect( QString( "<1>[    5.000000] Unable to handle kernel paging request at virtual address %1\n"
                    "<0>[    5.000001] Kernel panic - not syncing: Oops: Fatal exception" ).arg( address ) )
            .value( 0 ).meaning.join( "\n" );
    };
    ASSERT_TRUE( meaning( "dead000000000100" ).contains( "LIST_POISON" ) );
    ASSERT_TRUE( meaning( "006b6b6b6b6b6b6b" ).contains( "use-after-free" ) );
}

TEST( FaultDetectorTest, KernelLockupIsAWatchdog ) {
    const auto faults = detect(
            "[  200.000000] [C2] watchdog: BUG: soft lockup - CPU#2 stuck for 23s! [kworker/2:1:77]\n"
            "[  200.000001] [C2] CPU: 2 PID: 77 Comm: kworker/2:1 Not tainted 6.1.25-android14 #1\n"
            "[  200.000002] [C2] pc : max77705_irq_thread+0x20/0x100 [max77705]\n"
            "[  200.000003] [C2] Call trace:\n"
            "[  200.000004] [C2]  max77705_irq_thread+0x20/0x100 [max77705]\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_THAT( faults[0].kind, Eq( Fault::Watchdog ) );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "max77705" } ) );
    ASSERT_TRUE( faults[0].meaning.join( "" ).contains( "kworker/2:1:77" ) );
}

TEST( FaultDetectorTest, HungTaskGivesTheLockAndTheCaller ) {
    const auto faults = detect(
            "[  500.000000] INFO: task usb_daemon:1234 blocked for more than 120 seconds.\n"
            "[  500.000001]       Tainted: G           O      5.15.1 #1\n"
            "[  500.000002] Call trace:\n"
            "[  500.000003]  __switch_to+0x100/0x200\n"
            "[  500.000004]  __schedule+0x500/0x900\n"
            "[  500.000005]  schedule+0x40/0xa0\n"
            "[  500.000006]  schedule_preempt_disabled+0x10/0x20\n"
            "[  500.000007]  __mutex_lock+0x300/0x700\n"
            "[  500.000008]  mutex_lock+0x20/0x30\n"
            "[  500.000009]  typec_set_mode+0x34/0x90 [typec]\n"
            "[  500.000010]  el0_svc+0x10/0x20\n"
            "[  500.000011] INFO: task usb_daemon:1234 is blocked on a mutex likely owned by task pd_worker:88.\n"
            "[  530.000000] Kernel panic - not syncing: hung_task: blocked tasks\n" );
    ASSERT_THAT( faults.size(), Eq( 2 ) );
    // (what is certain first)
    ASSERT_THAT( faults[0].kind, Eq( Fault::Panic ) );
    const Fault& fault = faults[1];
    ASSERT_THAT( fault.kind, Eq( Fault::Deadlock ) );
    ASSERT_FALSE( fault.certain );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "typec" } ) );
    ASSERT_THAT( fault.locks.size(), Eq( 1 ) );
    ASSERT_THAT( fault.locks[0].waitsFor, Eq( QString( "mutex" ) ) );
    ASSERT_THAT( fault.locks[0].waitLocation, Eq( QString( "typec_set_mode+0x34/0x90 [typec]" ) ) );
    ASSERT_THAT( fault.locks[0].heldBy, Eq( QString( "pd_worker:88" ) ) );
}

TEST( FaultDetectorTest, LockdepGivesBothLocks ) {
    const auto faults = detect(
            "[   50.000000] ======================================================\n"
            "[   50.000001] WARNING: possible circular locking dependency detected\n"
            "[   50.000002] 5.15.1 #1 Tainted: G           O\n"
            "[   50.000003] ------------------------------------------------------\n"
            "[   50.000004] kworker/1:2/123 is trying to acquire lock:\n"
            "[   50.000005] ffffff8012345678 (&dwc->mutex){+.+.}-{3:3}, at: dwc3_suspend+0x20/0x80 [dwc3]\n"
            "[   50.000006] \n"
            "[   50.000007] but task is already holding lock:\n"
            "[   50.000008] ffffff8087654321 (&(&port->lock)->rlock){+.+.}-{3:3}, at: typec_work+0x44/0x100 [typec]\n"
            "[   50.000009] which lock already depends on the new lock.\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "dwc3", "typec" } ) );
    ASSERT_THAT( faults[0].locks.size(), Eq( 1 ) );
    const Fault::Lock& lock = faults[0].locks[0];
    ASSERT_THAT( lock.thread, Eq( QString( "kworker/1:2/123" ) ) );
    ASSERT_THAT( lock.waitsFor, Eq( QString( "&dwc->mutex" ) ) );
    ASSERT_THAT( lock.holds, Eq( QString( "&(&port->lock)->rlock" ) ) );
    ASSERT_THAT( lock.holdLocation, Eq( QString( "typec_work+0x44/0x100 [typec]" ) ) );
}

namespace {
QString thread( const char* name, int tid, const char* state, const QString& frames )
{
    return QString( "\"%1\" prio=5 tid=%2 %3\n  | group=\"main\" sCount=1\n  | held mutexes=\n%4\n" )
        .arg( name ).arg( tid ).arg( state, frames );
}
const char* const TRACE_START = "----- pid 1500 at 2026-10-27 01:55:16.723606552+0900 -----\nCmd line: system_server\n";
}

TEST( FaultDetectorTest, DeadlockOfTheThreadsGivesTheLocations ) {
    const QString text = TRACE_START
        + thread( "main", 1, "Blocked",
            "  at com.android.server.usb.UsbPortManager.getPorts(UsbPortManager.java:210)\n"
            "  - waiting to lock <0x0a1b2c3d> (a java.lang.Object) held by thread 25\n"
            "  at com.android.server.usb.UsbDeviceManager.update(UsbDeviceManager.java:900)\n"
            "  - locked <0x01020304> (a com.android.server.usb.UsbDeviceManager)" )
        + thread( "android.fg", 25, "Blocked",
            "  at com.android.server.usb.UsbDeviceManager.isReady(UsbDeviceManager.java:300)\n"
            "  - waiting to lock <0x01020304> (a com.android.server.usb.UsbDeviceManager) held by thread 1\n"
            "  at com.android.server.usb.UsbPortManager.handle(UsbPortManager.java:450)\n"
            "  - locked <0x0a1b2c3d> (a java.lang.Object)" )
        + thread( "binder:1", 30, "Blocked",
            "  at com.android.server.usb.UsbService.dump(UsbService.java:50)\n"
            "  - waiting to lock <0x01020304> (a com.android.server.usb.UsbDeviceManager) held by thread 1" )
        + "----- end 1500 -----\n";
    const auto faults = detect( text );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_TRUE( fault.certain );
    ASSERT_THAT( fault.kind, Eq( Fault::Deadlock ) );
    ASSERT_THAT( fault.timeText(), Eq( QString( "10-27 01:55:16.723" ) ) );
    ASSERT_THAT( fault.locks.size(), Eq( 2 ) );
    ASSERT_THAT( fault.locks[0].thread, Eq( QString( "\"main\" tid=1" ) ) );
    ASSERT_THAT( fault.locks[0].heldBy, Eq( QString( "\"android.fg\" tid=25" ) ) );
    ASSERT_THAT( fault.locks[0].waitLocation,
            Eq( QString( "com.android.server.usb.UsbPortManager.getPorts(UsbPortManager.java:210)" ) ) );
    ASSERT_THAT( fault.locks[0].holdLocation,
            Eq( QString( "com.android.server.usb.UsbDeviceManager.update(UsbDeviceManager.java:900)" ) ) );
    ASSERT_THAT( fault.locks[1].holdLocation,
            Eq( QString( "com.android.server.usb.UsbPortManager.handle(UsbPortManager.java:450)" ) ) );
    ASSERT_TRUE( fault.modules.contains( "UsbDeviceManager" ) );
    ASSERT_TRUE( fault.modules.contains( "UsbPortManager" ) );

    // Same traces in another section
    ASSERT_THAT( detect( text + "------ OTHER ------\n" + text ).size(), Eq( 1 ) );
}

TEST( FaultDetectorTest, LockHeldDuringABinderCallIsSuspected ) {
    const auto faults = detect( TRACE_START
        + thread( "main", 1, "Blocked",
            "  at com.a.Foo.get(Foo.java:1)\n"
            "  - waiting to lock <0x0a> (a com.a.Foo) held by thread 7" )
        + thread( "worker", 7, "Native",
            "  at android.os.BinderProxy.transactNative(Native method)\n"
            "  at android.os.BinderProxy.transact(BinderProxy.java:600)\n"
            "  at com.a.Foo.call(Foo.java:9)\n"
            "  - locked <0x0a> (a com.a.Foo)" ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
    ASSERT_THAT( faults[0].locks.size(), Eq( 2 ) );
    ASSERT_THAT( faults[0].locks[0].thread, Eq( QString( "\"worker\" tid=7" ) ) );
    ASSERT_THAT( faults[0].locks[0].holdLocation, Eq( QString( "com.a.Foo.call(Foo.java:9)" ) ) );
    ASSERT_TRUE( faults[0].meaning.join( "" ).contains( "binder" ) );
}

TEST( FaultDetectorTest, IdleThreadsAreNotADeadlock ) {
    ASSERT_TRUE( detect( TRACE_START + thread( "ReferenceQueueDaemon", 5, "Waiting",
            "  at java.lang.Object.wait(Native method)\n"
            "  - waiting on <0x0ba754fe> (a java.lang.Class<java.lang.ref.ReferenceQueue>)\n"
            "  at java.lang.Daemons$ReferenceQueueDaemon.runInternal(Daemons.java:262)\n"
            "  - locked <0x0ba754fe> (a java.lang.Class<java.lang.ref.ReferenceQueue>)" ) ).isEmpty() );
}

TEST( FaultDetectorTest, FrameworkWatchdogGivesTheLock ) {
    const QString start = "12-26 10:00:00.000  1000  1500  1600 W Watchdog: ";
    const auto faults = detect(
        start + "*** WATCHDOG KILLING SYSTEM PROCESS: Blocked in monitor com.android.server.am.ActivityManagerService "
            "on foreground thread (android.fg), Blocked in handler on main thread (main)\n"
        + start + "android.fg annotated stack trace:\n"
        + start + "    at com.android.server.am.ActivityManagerService.monitor(ActivityManagerService.java:15000)\n"
        + start + "    - waiting to lock <0x0a> (a com.android.server.am.ActivityManagerService)\n"
        + start + "main annotated stack trace:\n"
        + start + "    at com.android.server.usb.UsbService.run(UsbService.java:12)\n"
        + start + "    - locked <0x0a> (a com.android.server.am.ActivityManagerService)\n"
        + start + "*** GOODBYE!\n"
        "------ EVENT LOG ------\n"
        "12-26 10:00:00.001  1000  1500  1600 I watchdog: Blocked in monitor com.android.server.am.ActivityManagerService "
            "on foreground thread (android.fg), Blocked in handler on main thread (main)\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_THAT( fault.kind, Eq( Fault::Watchdog ) );
    ASSERT_THAT( fault.timeText(), Eq( QString( "12-26 10:00:00.000" ) ) );
    ASSERT_THAT( fault.details.size(), Eq( 2 ) );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "ActivityManagerService", "UsbService" } ) );
    ASSERT_THAT( fault.locks.size(), Eq( 2 ) );
    ASSERT_THAT( fault.locks[0].heldBy, Eq( QString( "main" ) ) );
    ASSERT_THAT( fault.locks[1].holdLocation,
            Eq( QString( "com.android.server.usb.UsbService.run(UsbService.java:12)" ) ) );
}

TEST( FaultDetectorTest, OnlyTheLongWaitsForALockAreKept ) {
    const QString line = "12-26 10:00:0%1.000  1000  2436  3078 W system_server: Long monitor contention with owner "
        "binder:2436_20 (8326) at void com.a.Search.get(int)(Search.java:12) waiters=0 in void com.b.Monitor.run() for %2\n";
    const auto faults = detect( line.arg( 1 ).arg( "245ms" ) + line.arg( 2 ).arg( "1.5s" ) + line.arg( 3 ).arg( "2.500s" ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
    ASSERT_THAT( faults[0].count, Eq( 2 ) );
    ASSERT_THAT( faults[0].line, Eq( 2 ) );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "Search", "Monitor" } ) );
    ASSERT_THAT( faults[0].locks[1].holdLocation, Eq( QString( "com.a.Search.get(Search.java:12)" ) ) );
}

TEST( FaultDetectorTest, OrdinaryLinesAreIgnored ) {
    FaultDetector detector;
    ASSERT_TRUE( detect(
            "[    1.000000] Kernel command line: errors=panic panic=5 softdog\n"
            "[    2.000000] init: mount /data errors=panic\n"
            "[    3.000000] !@Sync: 12\n"
            "[ro.boot.bootreason]: [reboot,shell]\n"
            "12-26 10:00:01.000  1000  2436  3078 I Watchdog: !@Sync: 12 [2026-12-26 10:00:01.000]\n"
            "12-26 10:00:02.000  1000  2436  3078 D BUG: : Kernel panic - not syncing in a text\n"
            "2026-09-04 02:59:56+0900 |    ON    | NP    | F946NKSS6GZH5", &detector ).isEmpty() );
    ASSERT_THAT( detector.bootReasons().size(), Eq( 1 ) );
}

TEST( FaultDetectorTest, ReasonsOfTheRestartsAreUsed ) {
    const auto faults = detect(
            "[ro.boot.bootreason]: [kernel_panic,null]\n"
            "2026-09-04 02:59:56+0900 |    ON    | DP    | F946NKSS6GZH5\n" );
    ASSERT_THAT( faults.size(), Eq( 2 ) );
    ASSERT_THAT( faults[0].kind, Eq( Fault::Panic ) );
    ASSERT_THAT( faults[1].kind, Eq( Fault::Watchdog ) );
}

TEST( FaultReportTest, ContentIsEscapedAndSaved ) {
    FaultReport report;
    report.faults = detect( TRACE_START + thread( "<b>main", 1, "Blocked",
                "  at com.a.Foo.get(Foo.java:1)\n"
                "  - waiting to lock <0x0a> (a com.a.Foo) held by thread 2" )
            + thread( "other", 2, "Native", "  at com.a.Foo.call(Foo.java:9)\n  - locked <0x0a> (a com.a.Foo)" ) );
    ASSERT_THAT( report.faults.size(), Eq( 1 ) );
    const QString html = FaultReport::toHtml( report.faults[0], 1, true );
    ASSERT_FALSE( html.contains( "<b>main" ) );
    ASSERT_TRUE( html.contains( "&lt;b&gt;main" ) );
    ASSERT_TRUE( html.contains( "href=\"line:" ) );
    ASSERT_TRUE( report.toMarkdown().contains( "Foo.java:9" ) );

    QString error;
    const QString directory = report.save( &error );
    ASSERT_FALSE( directory.isEmpty() );
    ASSERT_TRUE( QFile::exists( directory + "/faults.html" ) );
    ASSERT_TRUE( QFile::exists( directory + "/faults.md" ) );
    QDir( directory ).removeRecursively();
}

namespace {
// Lines of logcat of the same process
QString logcat( const char* time, int pid, const char* tag, const QStringList& messages )
{
    QString text;
    for ( const QString& message : messages )
        text += QString( "12-26 %1.000 10100 %2 %2 E %3: %4\n" ).arg( time ).arg( pid ).arg( tag, message );
    return text;
}
const QStringList JAVA_CRASH = {
    "FATAL EXCEPTION: main",
    "Process: com.example.app, PID: 1234",
    "java.lang.RuntimeException: Unable to start activity ComponentInfo{com.example.app/.Main}",
    "\tat android.app.ActivityThread.performLaunchActivity(ActivityThread.java:4000)",
    "Caused by: java.lang.NullPointerException: Attempt to invoke virtual method on a null object reference",
    "\tat android.widget.TextView.setText(TextView.java:10)",
    "\tat com.example.app.UsbScreen.show(UsbScreen.java:42)",
    "\tat com.example.app.Main.onCreate(Main.java:20)",
    "\t... 11 more" };
}

TEST( FaultDetectorTest, JavaCrashGivesTheCause ) {
    const QString crash = logcat( "10:00:00", 1234, "AndroidRuntime", JAVA_CRASH );
    // The other buffers have it too
    const auto faults = detect( crash.section( '\n', 0, 3 ) + "\n"
            + logcat( "10:00:00", 99, "AndroidRuntime", { "Shutting down VM" } )
            + crash.section( '\n', 4 ) + "------ EVENT LOG ------\n"
            "12-26 10:00:00.010  1000  1500  1600 I am_crash: [0,1234,com.example.app,550026822,"
            "java.lang.NullPointerException,Attempt to invoke, a method,UsbScreen.java,42]\n"
            "------ CRASH LOG ------\n" + crash );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_THAT( fault.kind, Eq( Fault::Crash ) );
    ASSERT_THAT( fault.line, Eq( 0 ) );
    ASSERT_TRUE( fault.title.startsWith( "com.example.app: NullPointerException - Attempt" ) );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "UsbScreen" } ) );
    ASSERT_THAT( detail( fault, "platform" ), Eq( QString( "com.example.app.UsbScreen.show(UsbScreen.java:42)" ) ) );
    ASSERT_TRUE( fault.meaning.join( "" ).contains( "RuntimeException" ) );
}

TEST( FaultDetectorTest, CrashIsFoundInTheEventsOrTheDropbox ) {
    auto faults = detect( "12-26 10:00:00.010  1000  1500  1600 I am_crash: [0,1234,com.example.app,550026822,"
            "java.lang.IllegalStateException,a, b,Foo.java,42]\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_THAT( faults[0].kind, Eq( Fault::Crash ) );
    ASSERT_TRUE( faults[0].title.contains( "IllegalStateException" ) );

    faults = detect( "------ DROPBOX SYSTEM SERVER CRASHES (x) ------\n"
            "2026-12-25 09:00:00 system_server_crash (text, 900 bytes)\n"
            "Process: system_server\n\n"
            "java.lang.IllegalStateException: wrong state\n"
            "\tat com.android.server.usb.UsbPortManager.update(UsbPortManager.java:7)\n"
            "------ 0.1s was the duration ------\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_THAT( faults[0].timeText(), Eq( QString( "12-25 09:00:00.000" ) ) );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "UsbPortManager" } ) );
    ASSERT_TRUE( faults[0].meaning.join( "" ).contains( "soft reboot" ) );
}

TEST( FaultDetectorTest, NativeCrashGivesTheLibrary ) {
    const QStringList tombstone = {
        "*** *** *** *** *** *** *** *** *** *** *** *** *** *** *** ***",
        "pid: 700, tid: 712, name: usb_worker  >>> /vendor/bin/hw/usb-service <<<",
        "signal 11 (SIGSEGV), code 1 (SEGV_MAPERR), fault addr 0x0000000000000008",
        "Cause: null pointer dereference",
        "backtrace:",
        "      #00 pc 0000000000012345  /apex/com.android.runtime/lib64/bionic/libc.so (memcpy+20) (BuildId: aa)",
        "      #01 pc 0000000000023456  /vendor/lib64/libusbhal.so (Usb::queryPorts(int, char*)+120) (BuildId: bb)",
        "--- --- --- --- ---",
        "      #00 pc 0000000000034567  /vendor/lib64/libother.so (wait+4)" };
    const QString text = logcat( "10:00:00", 700, "libc", { "Fatal signal 11 (SIGSEGV), code 1 (SEGV_MAPERR), "
            "fault addr 0x8 in tid 712 (usb_worker), pid 700 (usb-service)" } )
        + logcat( "10:00:01", 800, "DEBUG", tombstone );
    const auto faults = detect( text );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_THAT( fault.kind, Eq( Fault::NativeCrash ) );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "libusbhal.so" } ) );
    ASSERT_THAT( fault.stack.size(), Eq( 2 ) );
    ASSERT_TRUE( fault.title.contains( "Usb::queryPorts" ) ) << fault.title.toStdString();
    ASSERT_TRUE( fault.meaning.join( "" ).contains( "0x8" ) );
    ASSERT_THAT( detail( fault, "Cause" ), Eq( QString( "null pointer dereference" ) ) );

    // File of a tombstone
    ASSERT_THAT( detect( tombstone.join( "\n" ) ).value( 0 ).modules, Eq( QStringList{ "libusbhal.so" } ) );

    // Two processes at the same time
    const QString other = logcat( "10:00:00", 900, "libc", { "Fatal signal 6 (SIGABRT), code -1 (SI_QUEUE) in tid 900 "
            "(other), pid 900 (other)" } );
    ASSERT_THAT( detect( text.section( '\n', 0, 0 ) + "\n" + other + text.section( '\n', 1 ) ).size(), Eq( 2 ) );
}

namespace {
const QString ANR_LOGCAT = logcat( "10:00:05", 1500, "ActivityManager", {
        "ANR in com.example.app (com.example.app/.Main)", "PID: 1234",
        "Reason: Input dispatching timed out (com.example.app/.Main is not responding. Waited 5000ms)",
        "Load: 9.1 / 8.0 / 7.5", "  50% 1234/com.example.app: 40% user + 10% kernel" } );
QString anrTraces( const QString& frames, const char* state = "Native" )
{
    return "Subject: Input dispatching timed out\nTimeout: 5000\n\n"
        "----- pid 1234 at 2026-12-26 10:00:06.000000000+0900 -----\nCmd line: com.example.app\n"
        + thread( "main", 1, state, frames ) + "----- end 1234 -----\n"
        "----- pid 1500 at 2026-12-26 10:00:07.000000000+0900 -----\nCmd line: system_server\n"
        + thread( "main", 1, "Native", "  at android.os.MessageQueue.nativePollOnce(Native method)" );
}
const char* const BINDER_FRAMES = "  at android.os.BinderProxy.transactNative(Native method)\n"
    "  at android.os.BinderProxy.transact(BinderProxy.java:600)\n"
    "  at com.example.app.UsbScreen.show(UsbScreen.java:42)";
}

TEST( FaultDetectorTest, AnrUsesTheMainThreadOfTheTraces ) {
    FaultDetector detector;
    const auto faults = detect( ANR_LOGCAT
            + "12-26 10:00:05.010  1000  1500  1600 I am_anr  : [0,1234,com.example.app,550026822,Input dispatching timed out]\n"
            "------ VM TRACES AT LAST ANR (/data/anr/anr_1) ------\n" + anrTraces( BINDER_FRAMES ), &detector );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_THAT( fault.kind, Eq( Fault::Anr ) );
    ASSERT_THAT( fault.line, Eq( 0 ) );
    ASSERT_TRUE( fault.meaning.join( "" ).contains( "binder" ) || detail( fault, "main thread" ).contains( "binder" ) );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "com.example.app", "UsbScreen" } ) );
    ASSERT_THAT( fault.stack.size(), Eq( 3 ) );
    ASSERT_TRUE( detail( fault, "CPU" ).startsWith( "9.1" ) );
}

TEST( FaultDetectorTest, IdleMainThreadIsNotTheCause ) {
    const auto faults = detect( anrTraces( "  at android.os.MessageQueue.nativePollOnce(Native method)\n"
                "  at android.os.MessageQueue.next(MessageQueue.java:1)\n"
                "  at com.android.internal.os.ZygoteInit.main(ZygoteInit.java:972)" ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_TRUE( detail( faults[0], "main thread" ).contains( "idle" ) );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "com.example.app" } ) );
    ASSERT_THAT( faults[0].timeText(), Eq( QString( "12-26 10:00:06.000" ) ) );
}

TEST( FaultDetectorTest, AnrFilesOfTheDirectoryAreUsed ) {
    QTemporaryDir directory;
    const auto write = [&directory]( const char* name, const QString& text ) {
        QFile file( directory.filePath( name ) );
        file.open( QIODevice::WriteOnly );
        file.write( text.toUtf8() );
    };
    write( "anr_2026-12-26-10-00-06-001", anrTraces( BINDER_FRAMES ) );
    write( "anr_2026-10-01-10-00-06-001", anrTraces( BINDER_FRAMES ).replace( "2026-12-26", "2026-10-01" ) );
    write( "other", anrTraces( BINDER_FRAMES ) );
    const auto never = []() { return false; };

    // Only for a dumpState
    FaultDetector simple;
    ASSERT_TRUE( addAnrFiles( &simple, directory.filePath( "log" ), never ).isEmpty() );

    FaultDetector detector;
    const QStringList lines = ( "------ SYSTEM LOG ------\n" + ANR_LOGCAT ).split( '\n' );
    for ( int i = 0; i < lines.size(); ++i )
        detector.addLine( i, lines[i] );
    ASSERT_THAT( addAnrFiles( &detector, directory.filePath( "log" ), never ).size(), Eq( 2 ) );
    detector.finish( LineClock() );

    // One completes what is in the log, the other one is much older
    const auto faults = detector.faults();
    ASSERT_THAT( faults.size(), Eq( 2 ) );
    ASSERT_TRUE( faults[0].file.isEmpty() );
    ASSERT_THAT( faults[0].stack.size(), Eq( 3 ) );
    ASSERT_THAT( detail( faults[0], QString::fromUtf8( "자세한" ) ), Eq( QString( "anr_2026-12-26-10-00-06-001:1" ) ) );
    ASSERT_THAT( faults[1].lineText(), Eq( QString( "anr_2026-10-01-10-00-06-001:1" ) ) );
    // There is no link to a line of another file
    ASSERT_FALSE( FaultReport::toHtml( faults[1], 1, true ).contains( "href" ) );
}

TEST( FaultDetectorTest, OnlyTheKillsOfUsedApplicationsMatter ) {
    const auto kill = []( const char* name, int pid, int score ) {
        return logcat( "10:00:00", 1119, "lmkd", { QString( "Reclaim '%1' (%2), uid 10303, oom_score_adj %3, state 19(0) to "
                    "free 74328kB rss, 26872kB anon rss; reason: low watermark is breached" ).arg( name ).arg( pid ).arg( score ) } );
    };
    ASSERT_TRUE( detect( kill( "com.cached", 1, 995 ) + kill( "com.cached2", 2, 900 ) ).isEmpty() );
    auto faults = detect( kill( "com.cached", 1, 995 ) + kill( "com.previous", 2, 700 ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_THAT( faults[0].kind, Eq( Fault::LowMemory ) );
    ASSERT_FALSE( faults[0].certain );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "com.previous" } ) );
    faults = detect( kill( "com.previous", 2, 700 ) + kill( "com.front", 3, 0 ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_TRUE( faults[0].certain );
    ASSERT_THAT( faults[0].details.size(), Eq( 2 ) );

    faults = detect( "[  100.000000] Out of memory: Killed process 321 (surfaceflinger) total-vm:1kB, anon-rss:20480kB, "
            "oom_score_adj:-900\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "surfaceflinger" } ) );
}
