/*
SPDX-FileCopyrightText: 2022 David Edmundson <davidedmundson@kde.org>

SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QTest>

#include "../greeter/pamauthenticator.h"

// This test runs under the expectation that
// we are run with LD_PRELOAD=libpam_wrapper.so pamTest

class PamTest : public QObject {
    Q_OBJECT
public:
    PamTest();
private Q_SLOTS:
    void testLogin();
    void testWorkerExitIsRecoverable();
    void testCancelAndRestart();
};

PamTest::PamTest()
{
    if (!qgetenv("LD_PRELOAD").contains("libpam_wrapper.so")) {
        qFatal("This test must be run with pam_wrapper. See ctest");
    }

    qputenv("PAM_WRAPPER", "1");
    qputenv("PAM_WRAPPER_DEBUGLEVEL", "2"); // DEBUG level
    const QString serviceDir = QStringLiteral(PAM_TEST_SERVICE_DIR);
    const QString matrixFile = QStringLiteral(PAM_TEST_DB);
    if (!QFileInfo::exists(serviceDir + QStringLiteral("/test_service")) || !QFileInfo::exists(matrixFile)) {
        qFatal("The isolated PAM test fixtures are missing");
    }
    qputenv("PAM_WRAPPER_SERVICE_DIR", serviceDir.toUtf8());
    qputenv("PAM_MATRIX_PASSWD", matrixFile.toUtf8());
}

void PamTest::testLogin()
{
    PamAuthenticator auth(QStringLiteral("test_service"), QStringLiteral("test_user"));
    QSignalSpy readySpy(&auth, &PamAuthenticator::readyChanged);
    QSignalSpy promptSpy(&auth, &PamAuthenticator::prompt);
    QSignalSpy promptForSecretSpy(&auth, &PamAuthenticator::promptForSecret);
    QSignalSpy succeededSpy(&auth, &PamAuthenticator::succeeded);
    QSignalSpy failedSpy(&auth, &PamAuthenticator::failed);
    QSignalSpy busyChangedSpy(&auth, &PamAuthenticator::busyChanged);

    QVERIFY(auth.isReady() || readySpy.wait());
    QVERIFY(auth.isReady());

    // invalid password
    auth.tryUnlock();

    QVERIFY(promptForSecretSpy.wait());
    auth.respond("not_my_password");
    QVERIFY(failedSpy.wait());

    QVERIFY(promptSpy.count() == 0);
    QVERIFY(succeededSpy.count() == 0);
    QCOMPARE(busyChangedSpy.count(), 4); // busy, awaiting prompt, processing response, idle.

    // try again, with the right password
    auth.tryUnlock();
    QVERIFY(promptForSecretSpy.wait());
    auth.respond("my_password");
    QVERIFY(succeededSpy.wait());

    QCOMPARE(busyChangedSpy.count(), 8);
}

void PamTest::testWorkerExitIsRecoverable()
{
    PamAuthenticator auth(QStringLiteral("test_service"), QStringLiteral("test_user"));
    QSignalSpy readySpy(&auth, &PamAuthenticator::readyChanged);
    QSignalSpy promptForSecretSpy(&auth, &PamAuthenticator::promptForSecret);
    QSignalSpy succeededSpy(&auth, &PamAuthenticator::succeeded);
    QSignalSpy failedSpy(&auth, &PamAuthenticator::failed);

    QVERIFY(auth.isReady() || readySpy.wait());
    auth.tryUnlock();
    QVERIFY(promptForSecretSpy.wait());

    auto worker = auth.findChild<QProcess *>();
    QVERIFY(worker);
    worker->kill();
    QVERIFY(failedSpy.wait());
    QVERIFY(auth.isAvailable());

    // A new attempt must start a new worker, so the password can still be checked.
    auth.tryUnlock();
    QVERIFY(promptForSecretSpy.wait());
    auth.respond("my_password");
    QVERIFY(succeededSpy.wait());
}

void PamTest::testCancelAndRestart()
{
    PamAuthenticator auth(QStringLiteral("test_service"), QStringLiteral("test_user"));
    QSignalSpy readySpy(&auth, &PamAuthenticator::readyChanged);
    QSignalSpy promptForSecretSpy(&auth, &PamAuthenticator::promptForSecret);
    QSignalSpy succeededSpy(&auth, &PamAuthenticator::succeeded);
    QSignalSpy failedSpy(&auth, &PamAuthenticator::failed);

    QVERIFY(auth.isReady() || readySpy.wait());

    auth.tryUnlock();
    QVERIFY(promptForSecretSpy.wait());
    // the lock screen heartbeat keeps calling tryUnlock while the prompt is shown
    auth.tryUnlock();

    // cancel while the worker waits for the password, like the lock screen does when its UI hides
    auth.cancel();
    QVERIFY(!auth.isBusy());

    // keep trying, like the lock screen heartbeat, until the new worker is connected and prompts
    QTRY_VERIFY((auth.tryUnlock(), promptForSecretSpy.count() == 2));
    auth.respond("my_password");
    QVERIFY(succeededSpy.wait());

    // the cancelled authentication did not report a failure
    QCOMPARE(failedSpy.count(), 0);
}

QTEST_MAIN(PamTest)
#include "pamtest.moc"
