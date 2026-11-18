include(ECMMarkAsTest)

# Every test that compiles logging screen locker code needs a component of its own.
set(sonic_logging_component_SRC ${CMAKE_CURRENT_SOURCE_DIR}/sonic_logging_component.cpp)

#######################################
# LogindTest
#######################################
set(logindTest_SRCS
    logindtest.cpp
    fakelogind.cpp
    ../logind.cpp
    ${sonic_logging_component_SRC}
)

add_executable(logindTest ${logindTest_SRCS})
target_link_libraries(logindTest Qt::DBus Qt::Test KF6::I18n Sonic::Logging)
add_test(NAME ksmserver-logindTest COMMAND logindTest)
ecm_mark_as_test(logindTest)

#######################################
# AuthenticatorsTest
#######################################

add_executable(authenticatorsTest authenticatorstest.cpp ${sonic_logging_component_SRC})
target_link_libraries(authenticatorsTest Qt::Test kscreenlocker_authenticator)
add_test(NAME ksmserver-authenticatorsTest COMMAND authenticatorsTest)
ecm_mark_as_test(authenticatorsTest)

#######################################
# PamTest
#######################################

pkg_search_module(PamWrapper pam_wrapper>=1.1.6)
option(REQUIRE_PAM_REGRESSION_TESTS "Fail configuration when isolated PAM regression tests cannot be built" OFF)
set(SCREENLOCKER_DESKTOP_PACKAGE_DIR "" CACHE PATH "Path to the paired desktoppackage source tree")
option(REQUIRE_LOCKSCREEN_CONTRACT_TEST "Fail configuration when the paired production lockscreen theme is unavailable" OFF)
if (PamWrapper_FOUND)
    pkg_get_variable(PamWrapperModuleDir pam_wrapper "modules")
    set(PamTestServiceDir "${CMAKE_CURRENT_BINARY_DIR}/pam-services")
    file(MAKE_DIRECTORY "${PamTestServiceDir}")
    configure_file(data/test_service.in "${PamTestServiceDir}/test_service")
    find_library(PamWrapperLibrary NAMES pam_wrapper REQUIRED)
    set(PamTestEnvironment
        "LD_PRELOAD=${PamWrapperLibrary}"
        "PAM_WRAPPER=1"
        "PAM_WRAPPER_SERVICE_DIR=${PamTestServiceDir}"
        # pam_wrapper >= 1.1.6 supports disabling deepbind for sanitizer builds.
        "PAM_WRAPPER_DISABLE_DEEPBIND=1"
        "ASAN_OPTIONS=verify_asan_link_order=0"
    )
    add_library(pam_failure_delay_test_module MODULE pam_failure_delay_test_module.cpp)
    target_include_directories(pam_failure_delay_test_module PRIVATE ${PAM_INCLUDE_DIR})
    target_link_libraries(pam_failure_delay_test_module PRIVATE ${PAM_LIBRARIES})
    set_target_properties(pam_failure_delay_test_module PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        CXX_VISIBILITY_PRESET default
    )
    set(PamFailureDelayTestModule "${CMAKE_CURRENT_BINARY_DIR}/pam_failure_delay_test_module${CMAKE_SHARED_MODULE_SUFFIX}")
    configure_file(data/failure_delay_test.in "${PamTestServiceDir}/failure_delay_test")
    configure_file(data/promptless_failure_test.in "${PamTestServiceDir}/promptless_failure_test")
    add_executable(pamTest pamtest.cpp ${sonic_logging_component_SRC})
    add_dependencies(pamTest kscreenlocker_worker)
    target_link_libraries(pamTest Qt::Test kscreenlocker_authenticator)
    target_compile_definitions(pamTest PRIVATE
        PAM_TEST_SERVICE_DIR="${PamTestServiceDir}"
        PAM_TEST_DB="${CMAKE_CURRENT_SOURCE_DIR}/data/test_db"
    )
    add_test(NAME ksmserver-pamTest COMMAND pamTest)
    ecm_mark_as_test(pamTest)
    set_tests_properties(ksmserver-pamTest PROPERTIES
        TIMEOUT 30
        ENVIRONMENT "${PamTestEnvironment};PAM_MATRIX_PASSWD=${CMAKE_CURRENT_SOURCE_DIR}/data/test_db"
    )

    add_executable(pamDelayTest pamdelaytest.cpp ${sonic_logging_component_SRC})
    target_link_libraries(pamDelayTest Qt::Test kscreenlocker_authenticator)
    target_compile_definitions(pamDelayTest PRIVATE PAM_TEST_SERVICE_DIR="${PamTestServiceDir}")
    add_dependencies(pamDelayTest pam_failure_delay_test_module kscreenlocker_worker)
    add_test(NAME ksmserver-pamDelayTest COMMAND pamDelayTest)
    ecm_mark_as_test(pamDelayTest)
    set_tests_properties(ksmserver-pamDelayTest PROPERTIES
        TIMEOUT 30
        ENVIRONMENT "${PamTestEnvironment}"
    )

    add_executable(pamAuthenticatorsTest pamauthenticatorstest.cpp ${sonic_logging_component_SRC})
    target_link_libraries(pamAuthenticatorsTest Qt::Test kscreenlocker_authenticator)
    add_dependencies(pamAuthenticatorsTest pam_failure_delay_test_module kscreenlocker_worker)
    add_test(NAME ksmserver-pamAuthenticatorsTest COMMAND pamAuthenticatorsTest)
    ecm_mark_as_test(pamAuthenticatorsTest)
    set_tests_properties(ksmserver-pamAuthenticatorsTest PROPERTIES
        TIMEOUT 30
        ENVIRONMENT "${PamTestEnvironment}"
    )

    if(NOT KSCREENLOCKER_HAVE_PAM_FAIL_DELAY)
        add_executable(pamNativeDelayTest pamnativedelaytest.cpp ${sonic_logging_component_SRC})
        target_link_libraries(pamNativeDelayTest Qt::Test kscreenlocker_authenticator)
        add_dependencies(pamNativeDelayTest pam_failure_delay_test_module kscreenlocker_worker)
        add_test(NAME ksmserver-pamNativeDelayTest COMMAND pamNativeDelayTest)
        ecm_mark_as_test(pamNativeDelayTest)
        set_tests_properties(ksmserver-pamNativeDelayTest PROPERTIES
            TIMEOUT 30
            ENVIRONMENT "${PamTestEnvironment}"
        )
    endif()
elseif(REQUIRE_PAM_REGRESSION_TESTS)
    message(FATAL_ERROR "Isolated PAM regression tests require pam_wrapper >= 1.1.6")
endif()

if(EXISTS "${SCREENLOCKER_DESKTOP_PACKAGE_DIR}/contents/lockscreen/LockScreenUi.qml"
   AND EXISTS "${SCREENLOCKER_DESKTOP_PACKAGE_DIR}/contents/lockscreen/MainBlock.qml")
    add_executable(lockScreenContractTest lockscreencontracttest.cpp ${sonic_logging_component_SRC})
    target_link_libraries(lockScreenContractTest Qt::Test kscreenlocker_authenticator)
    target_compile_definitions(lockScreenContractTest PRIVATE
        SCREENLOCKER_LOCKSCREEN_UI="${SCREENLOCKER_DESKTOP_PACKAGE_DIR}/contents/lockscreen/LockScreenUi.qml"
        SCREENLOCKER_MAIN_BLOCK="${SCREENLOCKER_DESKTOP_PACKAGE_DIR}/contents/lockscreen/MainBlock.qml"
    )
    add_test(NAME ksmserver-lockScreenContractTest COMMAND lockScreenContractTest)
    ecm_mark_as_test(lockScreenContractTest)
    find_program(QMLLINT_EXECUTABLE NAMES qmllint6 qmllint)
    if(QMLLINT_EXECUTABLE)
        add_test(NAME ksmserver-lockScreenQmlLint
            COMMAND ${QMLLINT_EXECUTABLE}
                "${SCREENLOCKER_DESKTOP_PACKAGE_DIR}/contents/lockscreen/LockScreenUi.qml"
                "${SCREENLOCKER_DESKTOP_PACKAGE_DIR}/contents/lockscreen/MainBlock.qml"
        )
    elseif(REQUIRE_LOCKSCREEN_CONTRACT_TEST)
        message(FATAL_ERROR "The paired lockscreen contract test requires qmllint")
    endif()
elseif(REQUIRE_LOCKSCREEN_CONTRACT_TEST)
    message(FATAL_ERROR "The paired production lockscreen theme was required but SCREENLOCKER_DESKTOP_PACKAGE_DIR is invalid")
endif()


#######################################
# KeyboardGrabber
#######################################
add_executable(keyboardGrabber keyboardgrabber.cpp)
target_link_libraries(keyboardGrabber Qt::Core XCB::XCB)
ecm_mark_as_test(keyboardGrabber)

#######################################
# PointerGrabber
#######################################
add_executable(pointerGrabber pointergrabber.cpp)
target_link_libraries(pointerGrabber Qt::Core XCB::XCB)
ecm_mark_as_test(pointerGrabber)

#######################################
# LockWindowTest
#######################################
set(x11LockerTest_SRCS
    x11lockertest.cpp
    ../x11locker.cpp
    ../globalaccel.cpp
    ../abstractlocker.cpp
    ${sonic_logging_component_SRC}
)

add_executable(x11LockerTest ${x11LockerTest_SRCS})
target_link_libraries(x11LockerTest
    Sonic::Logging
    KF6::GlobalAccel
    KF6::I18n
    KF6::WindowSystem
    Qt::Test
    Qt::Widgets
    X11::X11
    XCB::XCB
    XCB::KEYSYMS
)

target_link_libraries(x11LockerTest Qt::GuiPrivate)

add_test(NAME ksmserver-x11LockerTest COMMAND x11LockerTest)
ecm_mark_as_test(x11LockerTest)

add_executable(virtualKeyboardLockTest virtualkeyboardtest.cpp
    ../greeter/greeterappearance.cpp ../greeter/greeterappearance.h
    ../greeter/virtualkeyboard.cpp ../greeter/virtualkeyboard.h
    ../x11locker.cpp ../globalaccel.cpp ../abstractlocker.cpp ${sonic_logging_component_SRC})
target_link_libraries(virtualKeyboardLockTest PRIVATE Sonic::Logging Qt::Test Qt::Widgets Qt::Quick Qt::GuiPrivate
    KF6::GlobalAccel KF6::I18n KF6::I18nQml KF6::WindowSystem KF6::ColorScheme KF6::ConfigCore Plasma::Plasma Qt::QuickControls2 X11::X11 XCB::XCB XCB::KEYSYMS XCB::XTEST)
qt_add_resources(virtualKeyboardLockTest keyboard_test_resources
    PREFIX "/kscreenlocker" BASE "${CMAKE_SOURCE_DIR}/greeter"
    FILES "${CMAKE_SOURCE_DIR}/greeter/virtualkeyboard.qml")
qt_add_resources(virtualKeyboardLockTest controls_test_config PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/greeter"
    FILES "${CMAKE_SOURCE_DIR}/greeter/qtquickcontrols2.conf")
target_compile_definitions(virtualKeyboardLockTest PRIVATE KEYBOARD_CLIENT_QML="${CMAKE_CURRENT_SOURCE_DIR}/virtualkeyboardtest.qml")
target_compile_definitions(virtualKeyboardLockTest PRIVATE KEYBOARD_CLIENT_SCREENSHOT="${CMAKE_CURRENT_BINARY_DIR}/keyboard-appearance.png")
find_program(XVFB_RUN_EXECUTABLE xvfb-run)
if(XVFB_RUN_EXECUTABLE)
    add_test(NAME ksmserver-virtualKeyboardLockTest COMMAND ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1920x1080x24"
        ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 SCREENLOCKER_KEYBOARD_TEST_ISOLATED=1
        $<TARGET_FILE:virtualKeyboardLockTest>)
else()
    add_test(NAME ksmserver-virtualKeyboardLockTest COMMAND virtualKeyboardLockTest)
    set_tests_properties(ksmserver-virtualKeyboardLockTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
set_tests_properties(ksmserver-virtualKeyboardLockTest PROPERTIES TIMEOUT 60)

add_executable(virtualKeyboardViewTest virtualkeyboardviewtest.cpp
    ../greeter/virtualkeyboard.cpp ../greeter/virtualkeyboard.h)
target_link_libraries(virtualKeyboardViewTest PRIVATE Qt::Test Qt::Quick Qt::GuiPrivate)
qt_add_resources(virtualKeyboardViewTest keyboard_view_test_resources
    PREFIX "/kscreenlocker" BASE "${CMAKE_SOURCE_DIR}/greeter"
    FILES "${CMAKE_SOURCE_DIR}/greeter/virtualkeyboard.qml")
add_test(NAME ksmserver-virtualKeyboardViewTest COMMAND virtualKeyboardViewTest)
set_tests_properties(ksmserver-virtualKeyboardViewTest PROPERTIES TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
ecm_mark_as_test(virtualKeyboardViewTest)
ecm_mark_as_test(virtualKeyboardLockTest)

add_executable(greeterAppearanceTest greeterappearancetest.cpp
    ../greeter/greeterappearance.cpp ../greeter/greeterappearance.h
    ../greeter/virtualkeyboard.cpp ../greeter/virtualkeyboard.h)
target_link_libraries(greeterAppearanceTest PRIVATE Qt::Test Qt::Quick Qt::QuickControls2 Qt::GuiPrivate KF6::I18nQml KF6::ColorScheme KF6::ConfigCore Plasma::Plasma)
target_compile_definitions(greeterAppearanceTest PRIVATE APPEARANCE_TEST_QML="${CMAKE_CURRENT_SOURCE_DIR}/greeterappearancetest.qml")
target_compile_definitions(greeterAppearanceTest PRIVATE APPEARANCE_TEST_SCREENSHOT="${CMAKE_CURRENT_BINARY_DIR}/greeter-appearance.png")
qt_add_resources(greeterAppearanceTest appearance_test_resources
    PREFIX "/kscreenlocker" BASE "${CMAKE_SOURCE_DIR}/greeter"
    FILES "${CMAKE_SOURCE_DIR}/greeter/virtualkeyboard.qml")
qt_add_resources(greeterAppearanceTest appearance_controls_config PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/greeter"
    FILES "${CMAKE_SOURCE_DIR}/greeter/qtquickcontrols2.conf")
if(XVFB_RUN_EXECUTABLE)
    # Xvfb refuses a screen smaller than its default 1280x1024 CRTC; the test window sets its own size
    add_test(NAME ksmserver-greeterAppearanceTest COMMAND ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1280x1024x24"
        ${CMAKE_COMMAND} -E env --unset=QT_QUICK_BACKEND QT_QPA_PLATFORM=xcb QSG_RHI_BACKEND=opengl LIBGL_ALWAYS_SOFTWARE=1
        $<TARGET_FILE:greeterAppearanceTest>)
else()
    add_test(NAME ksmserver-greeterAppearanceTest COMMAND greeterAppearanceTest)
    set_tests_properties(ksmserver-greeterAppearanceTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
set_tests_properties(ksmserver-greeterAppearanceTest PROPERTIES TIMEOUT 30)
ecm_mark_as_test(greeterAppearanceTest)
