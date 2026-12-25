/****************************************************************************
** Meta object code from reading C++ file 'tarsiaService.h'
**
** Created by: The Qt Meta Object Compiler version 69 (Qt 6.11.2)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "../../../../Tarsia/src/tarsiaService.h"
#include <QtCore/qmetatype.h>

#include <QtCore/qtmochelpers.h>

#include <memory>


#include <QtCore/qxptype_traits.h>
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'tarsiaService.h' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 69
#error "This file was generated using the moc from 6.11.2. It"
#error "cannot be used with the include files from this version of Qt."
#error "(The moc has changed too much.)"
#endif

#ifndef Q_CONSTINIT
#define Q_CONSTINIT
#endif

QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED
QT_WARNING_DISABLE_GCC("-Wuseless-cast")
namespace {
struct qt_meta_tag_ZN13tarsiaServiceE_t {};
} // unnamed namespace

template <> constexpr inline auto tarsiaService::qt_create_metaobjectdata<qt_meta_tag_ZN13tarsiaServiceE_t>()
{
    namespace QMC = QtMocConstants;
    QtMocHelpers::StringRefStorage qt_stringData {
        "tarsiaService",
        "containerStateChanged",
        "",
        "tarsiaService::ContainerState",
        "state",
        "sessionStateChanged",
        "tarsiaService::SessionState",
        "adbConnectionStatusChanged",
        "connected",
        "waylandCompositorRestartRequested",
        "errorOccurred",
        "tarsiaService::ServiceError",
        "error",
        "message",
        "remediation",
        "diagnosticFinished",
        "KernelDiagnostic",
        "diagnostic",
        "logMessage",
        "category",
        "scriptOperationStarted",
        "operation",
        "scriptOperationProgress",
        "percent",
        "statusText",
        "scriptOperationFinished",
        "success",
        "details",
        "googleDeviceIdFetched",
        "deviceIdOrError",
        "apkInstallStarted",
        "apkPath",
        "apkInstallProgress",
        "status",
        "apkInstallFinished",
        "handleSessionProcessFinished",
        "exitCode",
        "QProcess::ExitStatus",
        "exitStatus",
        "handleSessionProcessError",
        "QProcess::ProcessError",
        "handleSessionStdout",
        "handleSessionStderr",
        "checkSessionStartupStatus",
        "retryFullUi",
        "handleBootWatchdogTimeout",
        "handleAdbSocketConnected",
        "handleAdbSocketError",
        "ContainerState",
        "Stopped",
        "Starting",
        "Running",
        "Stopping",
        "Failed",
        "SessionState",
        "Idle",
        "Active",
        "Terminated",
        "ServiceError",
        "NoError",
        "KernelBinderMissing",
        "BinderfsNotMounted",
        "SystemdServiceFailed",
        "tarsiaSessionFailed",
        "tarsiaScriptsNotFound",
        "PythonScriptExecutionFailed",
        "AdbConnectionRefused",
        "AdbInstallFailed",
        "PermissionDenied"
    };

    QtMocHelpers::UintData qt_methods {
        // Signal 'containerStateChanged'
        QtMocHelpers::SignalData<void(tarsiaService::ContainerState)>(1, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 3, 4 },
        }}),
        // Signal 'sessionStateChanged'
        QtMocHelpers::SignalData<void(tarsiaService::SessionState)>(5, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 6, 4 },
        }}),
        // Signal 'adbConnectionStatusChanged'
        QtMocHelpers::SignalData<void(bool)>(7, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Bool, 8 },
        }}),
        // Signal 'waylandCompositorRestartRequested'
        QtMocHelpers::SignalData<void()>(9, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'errorOccurred'
        QtMocHelpers::SignalData<void(tarsiaService::ServiceError, const QString &, const QStringList &)>(10, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 11, 12 }, { QMetaType::QString, 13 }, { QMetaType::QStringList, 14 },
        }}),
        // Signal 'diagnosticFinished'
        QtMocHelpers::SignalData<void(const KernelDiagnostic &)>(15, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 16, 17 },
        }}),
        // Signal 'logMessage'
        QtMocHelpers::SignalData<void(const QString &, const QString &)>(18, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 19 }, { QMetaType::QString, 13 },
        }}),
        // Signal 'scriptOperationStarted'
        QtMocHelpers::SignalData<void(const QString &)>(20, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 21 },
        }}),
        // Signal 'scriptOperationProgress'
        QtMocHelpers::SignalData<void(const QString &, int, const QString &)>(22, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 21 }, { QMetaType::Int, 23 }, { QMetaType::QString, 24 },
        }}),
        // Signal 'scriptOperationFinished'
        QtMocHelpers::SignalData<void(const QString &, bool, const QString &)>(25, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 21 }, { QMetaType::Bool, 26 }, { QMetaType::QString, 27 },
        }}),
        // Signal 'googleDeviceIdFetched'
        QtMocHelpers::SignalData<void(bool, const QString &)>(28, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Bool, 26 }, { QMetaType::QString, 29 },
        }}),
        // Signal 'apkInstallStarted'
        QtMocHelpers::SignalData<void(const QString &)>(30, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 31 },
        }}),
        // Signal 'apkInstallProgress'
        QtMocHelpers::SignalData<void(const QString &, int, const QString &)>(32, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 31 }, { QMetaType::Int, 23 }, { QMetaType::QString, 33 },
        }}),
        // Signal 'apkInstallFinished'
        QtMocHelpers::SignalData<void(const QString &, bool, const QString &)>(34, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 31 }, { QMetaType::Bool, 26 }, { QMetaType::QString, 13 },
        }}),
        // Slot 'handleSessionProcessFinished'
        QtMocHelpers::SlotData<void(int, QProcess::ExitStatus)>(35, 2, QMC::AccessPrivate, QMetaType::Void, {{
            { QMetaType::Int, 36 }, { 0x80000000 | 37, 38 },
        }}),
        // Slot 'handleSessionProcessError'
        QtMocHelpers::SlotData<void(QProcess::ProcessError)>(39, 2, QMC::AccessPrivate, QMetaType::Void, {{
            { 0x80000000 | 40, 12 },
        }}),
        // Slot 'handleSessionStdout'
        QtMocHelpers::SlotData<void()>(41, 2, QMC::AccessPrivate, QMetaType::Void),
        // Slot 'handleSessionStderr'
        QtMocHelpers::SlotData<void()>(42, 2, QMC::AccessPrivate, QMetaType::Void),
        // Slot 'checkSessionStartupStatus'
        QtMocHelpers::SlotData<void()>(43, 2, QMC::AccessPrivate, QMetaType::Void),
        // Slot 'retryFullUi'
        QtMocHelpers::SlotData<void()>(44, 2, QMC::AccessPrivate, QMetaType::Void),
        // Slot 'handleBootWatchdogTimeout'
        QtMocHelpers::SlotData<void()>(45, 2, QMC::AccessPrivate, QMetaType::Void),
        // Slot 'handleAdbSocketConnected'
        QtMocHelpers::SlotData<void()>(46, 2, QMC::AccessPrivate, QMetaType::Void),
        // Slot 'handleAdbSocketError'
        QtMocHelpers::SlotData<void()>(47, 2, QMC::AccessPrivate, QMetaType::Void),
    };
    QtMocHelpers::UintData qt_properties {
    };
    QtMocHelpers::UintData qt_enums {
        // enum 'ContainerState'
        QtMocHelpers::EnumData<enum ContainerState>(48, 48, QMC::EnumIsScoped).add({
            {   49, ContainerState::Stopped },
            {   50, ContainerState::Starting },
            {   51, ContainerState::Running },
            {   52, ContainerState::Stopping },
            {   53, ContainerState::Failed },
        }),
        // enum 'SessionState'
        QtMocHelpers::EnumData<enum SessionState>(54, 54, QMC::EnumIsScoped).add({
            {   55, SessionState::Idle },
            {   50, SessionState::Starting },
            {   56, SessionState::Active },
            {   52, SessionState::Stopping },
            {   57, SessionState::Terminated },
            {   53, SessionState::Failed },
        }),
        // enum 'ServiceError'
        QtMocHelpers::EnumData<enum ServiceError>(58, 58, QMC::EnumIsScoped).add({
            {   59, ServiceError::NoError },
            {   60, ServiceError::KernelBinderMissing },
            {   61, ServiceError::BinderfsNotMounted },
            {   62, ServiceError::SystemdServiceFailed },
            {   63, ServiceError::tarsiaSessionFailed },
            {   64, ServiceError::tarsiaScriptsNotFound },
            {   65, ServiceError::PythonScriptExecutionFailed },
            {   66, ServiceError::AdbConnectionRefused },
            {   67, ServiceError::AdbInstallFailed },
            {   68, ServiceError::PermissionDenied },
        }),
    };
    return QtMocHelpers::metaObjectData<tarsiaService, qt_meta_tag_ZN13tarsiaServiceE_t>(QMC::MetaObjectFlag{}, qt_stringData,
            qt_methods, qt_properties, qt_enums);
}
Q_CONSTINIT const QMetaObject tarsiaService::staticMetaObject = { {
    QMetaObject::SuperData::link<QObject::staticMetaObject>(),
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN13tarsiaServiceE_t>.stringdata,
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN13tarsiaServiceE_t>.data,
    qt_static_metacall,
    nullptr,
    qt_staticMetaObjectRelocatingContent<qt_meta_tag_ZN13tarsiaServiceE_t>.metaTypes,
    nullptr
} };

void tarsiaService::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    auto *_t = static_cast<tarsiaService *>(_o);
    if (_c == QMetaObject::InvokeMetaMethod) {
        switch (_id) {
        case 0: _t->containerStateChanged((*reinterpret_cast<std::add_pointer_t<tarsiaService::ContainerState>>(_a[1]))); break;
        case 1: _t->sessionStateChanged((*reinterpret_cast<std::add_pointer_t<tarsiaService::SessionState>>(_a[1]))); break;
        case 2: _t->adbConnectionStatusChanged((*reinterpret_cast<std::add_pointer_t<bool>>(_a[1]))); break;
        case 3: _t->waylandCompositorRestartRequested(); break;
        case 4: _t->errorOccurred((*reinterpret_cast<std::add_pointer_t<tarsiaService::ServiceError>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<QStringList>>(_a[3]))); break;
        case 5: _t->diagnosticFinished((*reinterpret_cast<std::add_pointer_t<KernelDiagnostic>>(_a[1]))); break;
        case 6: _t->logMessage((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[2]))); break;
        case 7: _t->scriptOperationStarted((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1]))); break;
        case 8: _t->scriptOperationProgress((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<int>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[3]))); break;
        case 9: _t->scriptOperationFinished((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<bool>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[3]))); break;
        case 10: _t->googleDeviceIdFetched((*reinterpret_cast<std::add_pointer_t<bool>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[2]))); break;
        case 11: _t->apkInstallStarted((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1]))); break;
        case 12: _t->apkInstallProgress((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<int>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[3]))); break;
        case 13: _t->apkInstallFinished((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<bool>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[3]))); break;
        case 14: _t->handleSessionProcessFinished((*reinterpret_cast<std::add_pointer_t<int>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<QProcess::ExitStatus>>(_a[2]))); break;
        case 15: _t->handleSessionProcessError((*reinterpret_cast<std::add_pointer_t<QProcess::ProcessError>>(_a[1]))); break;
        case 16: _t->handleSessionStdout(); break;
        case 17: _t->handleSessionStderr(); break;
        case 18: _t->checkSessionStartupStatus(); break;
        case 19: _t->retryFullUi(); break;
        case 20: _t->handleBootWatchdogTimeout(); break;
        case 21: _t->handleAdbSocketConnected(); break;
        case 22: _t->handleAdbSocketError(); break;
        default: ;
        }
    }
    if (_c == QMetaObject::IndexOfMethod) {
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(tarsiaService::ContainerState )>(_a, &tarsiaService::containerStateChanged, 0))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(tarsiaService::SessionState )>(_a, &tarsiaService::sessionStateChanged, 1))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(bool )>(_a, &tarsiaService::adbConnectionStatusChanged, 2))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)()>(_a, &tarsiaService::waylandCompositorRestartRequested, 3))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(tarsiaService::ServiceError , const QString & , const QStringList & )>(_a, &tarsiaService::errorOccurred, 4))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const KernelDiagnostic & )>(_a, &tarsiaService::diagnosticFinished, 5))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const QString & , const QString & )>(_a, &tarsiaService::logMessage, 6))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const QString & )>(_a, &tarsiaService::scriptOperationStarted, 7))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const QString & , int , const QString & )>(_a, &tarsiaService::scriptOperationProgress, 8))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const QString & , bool , const QString & )>(_a, &tarsiaService::scriptOperationFinished, 9))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(bool , const QString & )>(_a, &tarsiaService::googleDeviceIdFetched, 10))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const QString & )>(_a, &tarsiaService::apkInstallStarted, 11))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const QString & , int , const QString & )>(_a, &tarsiaService::apkInstallProgress, 12))
            return;
        if (QtMocHelpers::indexOfMethod<void (tarsiaService::*)(const QString & , bool , const QString & )>(_a, &tarsiaService::apkInstallFinished, 13))
            return;
    }
}

const QMetaObject *tarsiaService::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *tarsiaService::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_staticMetaObjectStaticContent<qt_meta_tag_ZN13tarsiaServiceE_t>.strings))
        return static_cast<void*>(this);
    return QObject::qt_metacast(_clname);
}

int tarsiaService::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QObject::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 23)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 23;
    }
    if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 23)
            *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType();
        _id -= 23;
    }
    return _id;
}

// SIGNAL 0
void tarsiaService::containerStateChanged(tarsiaService::ContainerState _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 0, nullptr, _t1);
}

// SIGNAL 1
void tarsiaService::sessionStateChanged(tarsiaService::SessionState _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 1, nullptr, _t1);
}

// SIGNAL 2
void tarsiaService::adbConnectionStatusChanged(bool _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 2, nullptr, _t1);
}

// SIGNAL 3
void tarsiaService::waylandCompositorRestartRequested()
{
    QMetaObject::activate(this, &staticMetaObject, 3, nullptr);
}

// SIGNAL 4
void tarsiaService::errorOccurred(tarsiaService::ServiceError _t1, const QString & _t2, const QStringList & _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 4, nullptr, _t1, _t2, _t3);
}

// SIGNAL 5
void tarsiaService::diagnosticFinished(const KernelDiagnostic & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 5, nullptr, _t1);
}

// SIGNAL 6
void tarsiaService::logMessage(const QString & _t1, const QString & _t2)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 6, nullptr, _t1, _t2);
}

// SIGNAL 7
void tarsiaService::scriptOperationStarted(const QString & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 7, nullptr, _t1);
}

// SIGNAL 8
void tarsiaService::scriptOperationProgress(const QString & _t1, int _t2, const QString & _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 8, nullptr, _t1, _t2, _t3);
}

// SIGNAL 9
void tarsiaService::scriptOperationFinished(const QString & _t1, bool _t2, const QString & _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 9, nullptr, _t1, _t2, _t3);
}

// SIGNAL 10
void tarsiaService::googleDeviceIdFetched(bool _t1, const QString & _t2)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 10, nullptr, _t1, _t2);
}

// SIGNAL 11
void tarsiaService::apkInstallStarted(const QString & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 11, nullptr, _t1);
}

// SIGNAL 12
void tarsiaService::apkInstallProgress(const QString & _t1, int _t2, const QString & _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 12, nullptr, _t1, _t2, _t3);
}

// SIGNAL 13
void tarsiaService::apkInstallFinished(const QString & _t1, bool _t2, const QString & _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 13, nullptr, _t1, _t2, _t3);
}
QT_WARNING_POP
