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


#include "scenariolist.h"

#include <QCoreApplication>
#include <QFile>
#include <QSet>
#include <QStringList>
#include <QTextCodec>

namespace ScenarioList {

namespace {
// Recommended for the topics of the repetitions, in the format of the file
const char* const BUILT_IN =
    "[USB]\n"
    "PC에 MTP로 연결|단말을 MTP(파일 전송) 모드로 PC에 연결\n"
    "잠금해제 후 PC에 MTP로 연결|단말의 화면 잠금을 해제한 뒤 MTP(파일 전송) 모드로 PC에 연결\n"
    "PC에 연결된 상태에서 잠금해제|화면이 잠긴 단말을 PC에 연결한 뒤 잠금을 해제하여 MTP(파일 전송) 사용\n"
    "PC에서 분리|PC에 연결된 단말에서 USB 케이블을 분리\n"
    "단말에 USB 이어폰 연결|단말에 USB(Type-C) 이어폰을 연결(단말이 호스트)\n"
    "잠금해제 후 단말에 USB 이어폰 연결|단말의 화면 잠금을 해제한 뒤 USB(Type-C) 이어폰을 연결(단말이 호스트)\n"
    "단말에서 USB 이어폰 분리|단말에 연결된 USB(Type-C) 이어폰을 분리\n"
    "단말에 USB 메모리 연결|단말에 USB 메모리를 연결(OTG, 단말이 호스트)\n"
    "충전기 연결|단말에 USB 충전기를 연결\n"
    "USB 테더링 사용|PC에 연결된 단말에서 USB 테더링을 켬\n"
    "USB 연결이 반복해서 끊김|USB 연결이 끊어졌다가 다시 연결되는 동작이 반복됨\n"
    "[Vibrator]\n"
    "전화 수신 진동|전화가 와서 진동이 반복됨\n"
    "알림 진동|메시지 등의 알림이 와서 진동함\n"
    "터치 진동|키보드나 버튼을 터치하여 짧게 진동함\n"
    "알람 진동|알람이 울려 진동이 반복되고, 사용자가 알람을 끔\n"
    "진동이 울리지 않음|진동 요청이 있었지만 무음, 방해 금지, 설정, 오류 등으로 진동하지 않음\n"
    "[Battery]\n"
    "유선 충전 시작|단말에 유선 충전기를 연결하여 충전이 시작됨\n"
    "고속 충전|고속 충전기를 연결하여 고속 충전으로 전환됨\n"
    "무선 충전 시작|단말을 무선 충전기에 올려 충전이 시작됨\n"
    "충전 완료|배터리가 가득 차서 충전이 끝남\n"
    "온도로 충전 제한|온도가 높거나 낮아서 충전 전류가 제한되거나 충전이 중단됨\n"
    "충전기 분리|충전 중인 단말에서 충전기를 분리\n"
    "[Audio]\n"
    "스피커로 음악 재생|단말의 스피커로 음악 재생을 시작하고 멈춤\n"
    "USB 이어폰으로 출력 전환|재생 중에 USB 이어폰을 연결하여 소리가 이어폰으로 나옴\n"
    "블루투스로 출력 전환|재생 중에 블루투스 이어폰을 연결하여 소리가 이어폰으로 나옴\n"
    "통화 음성|전화 통화를 시작하고 끝낼 때의 음성 경로 변경\n"
    "소리가 끊기거나 나오지 않음|재생 중 소리가 끊기거나(underrun) 나오지 않음\n"
    "[Wi-Fi]\n"
    "Wi-Fi 켜고 AP에 연결|Wi-Fi를 켜고 저장된 AP에 연결하여 IP 주소를 받음\n"
    "Wi-Fi 연결 끊김|연결된 AP와의 Wi-Fi 연결이 끊어짐\n"
    "비밀번호 오류로 연결 실패|비밀번호가 틀려 AP 인증에 실패함\n"
    "AP 간 로밍|이동 중에 신호가 더 강한 다른 AP로 전환됨\n"
    "모바일 데이터로 전환|Wi-Fi 신호가 약해 모바일 데이터로 전환됨\n"
    "[Bluetooth]\n"
    "블루투스 이어폰 연결|페어링된 블루투스 이어폰이 연결됨\n"
    "새 기기 페어링|새 블루투스 기기를 검색하여 페어링\n"
    "블루투스 연결 끊김|연결된 블루투스 기기와의 연결이 끊어짐\n"
    "블루투스 이어폰으로 음악 재생|블루투스 이어폰(A2DP)으로 음악을 재생\n"
    "블루투스 이어폰으로 통화|블루투스 이어폰(HFP)으로 통화\n"
    "[Thermal]\n"
    "발열로 성능 제한|온도가 올라 CPU나 GPU의 성능이 제한됨\n"
    "발열로 충전 제한|충전 중 온도가 올라 충전 전류가 제한됨\n"
    "온도가 내려가 제한 해제|온도가 내려가 성능이나 충전 제한이 풀림\n"
    "발열로 앱 종료 또는 전원 차단|온도가 너무 높아 앱이나 단말이 종료됨\n"
    "[USB 이벤트]\n"
    "케이블 연결 감지|USB 케이블이 단말에 꽂힌 것을 감지한 순간\n"
    "케이블 분리 감지|USB 케이블이 단말에서 빠진 것을 감지한 순간\n"
    "PC와 USB 연결 완료|PC가 단말을 인식하여 USB 설정(CONFIGURED)이 끝난 순간\n"
    "USB 연결 끊김|USB 상태가 DISCONNECTED로 바뀐 순간\n"
    "USB 모드 변경|USB 기능(MTP, 충전 전용, 테더링 등)이 바뀐 순간\n"
    "USB 기기 연결 (OTG)|단말에 연결된 USB 이어폰, 메모리 등의 기기가 인식된 순간\n"
    "USB 기기 분리 (OTG)|단말에 연결된 USB 이어폰, 메모리 등의 기기가 제거된 순간\n"
    "USB 오류|USB 연결이나 통신 오류가 발생한 순간\n"
    "[Vibrator 이벤트]\n"
    "진동 시작|진동이 시작된 순간\n"
    "진동 종료|진동이 끝나거나 취소된 순간\n"
    "진동 요청 무시|진동 요청이 설정이나 다른 진동 때문에 무시된 순간\n"
    "[Battery 이벤트]\n"
    "충전기 연결|충전기가 연결된 순간\n"
    "충전기 분리|충전기가 분리된 순간\n"
    "고속 충전 전환|고속 충전으로 바뀐 순간\n"
    "충전 완료|배터리가 가득 차 충전이 끝난 순간\n"
    "배터리 잔량 변경|배터리 잔량(%)이 바뀐 순간\n"
    "충전 중단|온도나 오류로 충전이 멈춘 순간\n"
    "[Audio 이벤트]\n"
    "재생 시작|소리 재생이 시작된 순간\n"
    "재생 중지|소리 재생이 멈춘 순간\n"
    "출력 장치 변경|소리가 나오는 장치(스피커, 이어폰, 블루투스)가 바뀐 순간\n"
    "볼륨 변경|볼륨이 바뀐 순간\n"
    "소리 끊김|재생 중 underrun이 발생한 순간\n"
    "[Wi-Fi 이벤트]\n"
    "Wi-Fi 연결 완료|AP에 연결된 순간\n"
    "Wi-Fi 연결 끊김|AP와의 연결이 끊어진 순간\n"
    "Wi-Fi 켜짐/꺼짐|Wi-Fi가 켜지거나 꺼진 순간\n"
    "로밍|다른 AP로 전환된 순간\n"
    "인증 실패|AP 인증에 실패한 순간\n"
    "[Bluetooth 이벤트]\n"
    "블루투스 기기 연결|블루투스 기기가 연결된 순간\n"
    "블루투스 기기 연결 끊김|블루투스 기기와의 연결이 끊어진 순간\n"
    "블루투스 켜짐/꺼짐|블루투스가 켜지거나 꺼진 순간\n"
    "페어링 완료|블루투스 기기와 페어링이 끝난 순간\n"
    "[Thermal 이벤트]\n"
    "발열 단계 변경|발열 상태(thermal status)가 바뀐 순간\n"
    "성능 제한 시작|발열로 CPU나 GPU의 성능 제한이 시작된 순간\n"
    "성능 제한 해제|발열로 걸린 성능 제한이 풀린 순간\n";
}

QString fileName()
{
    return QCoreApplication::applicationDirPath() + "/scenario.txt";
}

QList<Scenario> load()
{
    QFile file( fileName() );
    return file.open( QIODevice::ReadOnly ) ?
        parse( file.readAll() ) : QList<Scenario>();
}

QList<Scenario> parse( const QByteArray& content )
{
    QTextCodec::ConverterState state;
    QString text = QTextCodec::codecForName( "UTF-8" )->toUnicode(
            content.constData(), content.size(), &state );
    if ( state.invalidChars > 0 || state.remainingChars > 0 ) {
        // Probably saved by an old Korean text editor
        if ( QTextCodec* codec = QTextCodec::codecForName( "CP949" ) )
            text = codec->toUnicode( content );
    }
    if ( text.startsWith( QChar( 0xFEFF ) ) )
        text.remove( 0, 1 );

    QList<Scenario> scenarios;
    QString module;
    for ( const QString& line : text.split( '\n' ) ) {
        // Only the first separator matters
        const int separator = line.indexOf( '|' );
        if ( separator < 0 ) {
            const QString title = line.trimmed();
            if ( title.startsWith( '[' ) && title.endsWith( ']' ) )
                module = title.mid( 1, title.size() - 2 ).trimmed();
            continue;
        }

        const Scenario scenario = { line.left( separator ).trimmed(),
            line.mid( separator + 1 ).trimmed(), module };
        if ( !scenario.name.isEmpty() && !scenario.description.isEmpty() )
            scenarios << scenario;
    }

    return scenarios;
}

QString eventsOf( const QString& module )
{
    return module + QString::fromUtf8( " 이벤트" );
}

QList<Scenario> recommended( const QString& module, const QList<Scenario>& from_file )
{
    const auto is_module = [&module]( const Scenario& scenario ) {
        return scenario.module.compare( module, Qt::CaseInsensitive ) == 0; };

    QList<Scenario> scenarios;
    QSet<QString> known;
    for ( const Scenario& scenario : from_file ) {
        if ( scenario.module.isEmpty() )
            known << scenario.name;
        else if ( is_module( scenario ) )
            scenarios << scenario;
    }
    if ( scenarios.isEmpty() ) {
        static const QList<Scenario> built_in = parse( BUILT_IN );
        for ( const Scenario& scenario : built_in )
            if ( is_module( scenario ) )
                scenarios << scenario;
    }

    QList<Scenario> result;
    for ( const Scenario& scenario : scenarios )
        if ( !known.contains( scenario.name ) )
            result << scenario;
    return result;
}

}
