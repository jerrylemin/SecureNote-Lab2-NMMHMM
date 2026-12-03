cmake_minimum_required(VERSION 3.24)
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(SecureNote VERSION 1.4.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8 /W4)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network)
find_package(OpenSSL 3.2 REQUIRED)
find_package(unofficial-sodium CONFIG REQUIRED)
find_package(Drogon CONFIG REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

add_library(securenote_trace STATIC telemetry/Trace.cpp)
target_include_directories(securenote_trace PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(securenote_trace PUBLIC Qt6::Core)

add_library(securenote_crypto STATIC
    crypto/AesGcm.cpp
    crypto/FileCipher.cpp
    crypto/KeyEnvelope.cpp
    crypto/EnvelopeSignature.cpp
)
target_include_directories(securenote_crypto PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(securenote_crypto PUBLIC securenote_trace PRIVATE OpenSSL::Crypto unofficial-sodium::sodium)

add_library(securenote_auth_crypto STATIC
    server/security/Password.cpp
    server/security/AccessToken.cpp
)
target_include_directories(securenote_auth_crypto PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(securenote_auth_crypto PUBLIC securenote_trace PRIVATE unofficial-sodium::sodium)

add_library(securenote_storage STATIC
    client/local_storage/IdentityVault.cpp
    client/local_storage/VaultBackup.cpp
    server/database/Database.cpp
    server/database/QueryValues.cpp
    server/notes/NoteStorage.cpp
    server/notes/NoteRecovery.cpp
)
target_include_directories(securenote_storage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(securenote_storage PUBLIC Qt6::Core
    PRIVATE securenote_crypto unofficial-sodium::sodium Crypt32 unofficial::sqlite3::sqlite3)

add_library(securenote_operator STATIC server/application/OperatorActivity.cpp server/application/OperatorPipe.cpp)
target_link_libraries(securenote_operator PUBLIC securenote_storage Drogon::Drogon
    PRIVATE unofficial::sqlite3::sqlite3 Advapi32)

add_library(securenote_accounts STATIC
    server/auth/Accounts.cpp
    server/shares/Shares.cpp
)
target_link_libraries(securenote_accounts PUBLIC securenote_storage securenote_auth_crypto securenote_crypto
    PRIVATE unofficial::sqlite3::sqlite3 securenote_operator)

add_library(securenote_note_codec STATIC
    client/notes/NoteCodec.cpp
    client/notes/ShareCodec.cpp
)
target_link_libraries(securenote_note_codec PUBLIC securenote_crypto PRIVATE unofficial-sodium::sodium)

add_library(securenote_windows_preview STATIC client/ui/PdfPreview.cpp client/ui/WindowsImage.cpp)
target_link_libraries(securenote_windows_preview PUBLIC Qt6::Gui PRIVATE windowsapp windowscodecs ole32)

add_library(securenote_lan STATIC discovery/Discovery.cpp)
target_include_directories(securenote_lan PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(securenote_lan PUBLIC Qt6::Network PRIVATE Iphlpapi Ole32)

add_library(securenote_http STATIC
    server/application/Server.cpp
    server/auth/AuthRoutes.cpp
    server/notes/NoteRoutes.cpp
    server/shares/ShareRoutes.cpp
    launcher/StopEvent.cpp
)
target_link_libraries(securenote_http PUBLIC securenote_accounts
    PRIVATE Drogon::Drogon unofficial-sodium::sodium securenote_operator securenote_lan)

qt_add_executable(SecureNote WIN32
    main.cpp
    resources/SecureNote.rc
    launcher/TlsIdentity.cpp
    launcher/ServerProcess.cpp
    launcher/LanFirewall.cpp
    client/network/ApiClient.cpp
    client/notes/NoteTransfer.cpp
    client/ui/AccountDialogs.cpp
    client/ui/Appearance.cpp
    client/ui/CryptoInspector.cpp
    client/ui/ConnectionWindow.cpp
    client/ui/ConnectionStartup.cpp
    client/ui/ConnectionAccount.cpp
    client/ui/NotesWindow.cpp
    client/ui/NotesMenus.cpp
    client/ui/NotesWindowTransfer.cpp
    client/ui/NotesWindowEdit.cpp
    client/ui/NotesWindowDetails.cpp
    client/ui/NotePreview.cpp
    client/ui/ShareDialogs.cpp
    client/ui/ShareStatus.cpp
    client/ui/dashboard/Dashboard.cpp

)
target_link_libraries(SecureNote PRIVATE Qt6::Widgets Qt6::Network
    securenote_http securenote_note_codec securenote_windows_preview securenote_lan OleAut32 Ole32 Shell32 OpenSSL::Crypto unofficial-sodium::sodium)

add_library(securenote_dashboard STATIC
    client/ui/dashboard/Nodes.cpp
    client/ui/dashboard/Connections.cpp
    client/ui/dashboard/Animations.cpp
    client/ui/dashboard/EventMonitor.cpp
    client/ui/dashboard/EventLog.cpp
    client/ui/dashboard/Layout.cpp
    client/ui/dashboard/Rendering.cpp
    client/ui/dashboard/Replay.cpp
    client/ui/dashboard/OperationHistory.cpp
)
target_link_libraries(securenote_dashboard PUBLIC Qt6::Widgets securenote_trace)
target_link_libraries(SecureNote PRIVATE securenote_dashboard)

qt_add_executable(SecureNote-Dashboard WIN32
    global_dashboard/main.cpp
    global_dashboard/DashboardWindow.cpp
    client/ui/Appearance.cpp
    global_dashboard/SecureNote-Dashboard.rc
)
target_link_libraries(SecureNote-Dashboard PRIVATE securenote_dashboard Qt6::Network)

include(CTest)
if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)
    add_executable(securenote_tests
        ../project_02_test/AesGcmTest.cpp
        ../project_02_test/FileCipherTest.cpp
        ../project_02_test/KeyEnvelopeTest.cpp
        ../project_02_test/PasswordTest.cpp
        ../project_02_test/EnvelopeSignatureTest.cpp
        ../project_02_test/AccessTokenTest.cpp
        ../project_02_test/AccountsTest.cpp
        ../project_02_test/SharesTest.cpp
        ../project_02_test/IdentityVaultTest.cpp
        ../project_02_test/ShareCodecTest.cpp
    )
    target_link_libraries(securenote_tests PRIVATE securenote_accounts securenote_note_codec GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(securenote_tests DISCOVERY_MODE PRE_TEST)

    qt_add_executable(securenote_integration
        ../project_02_test/IntegrationTest.cpp
        client/network/ApiClient.cpp
        launcher/TlsIdentity.cpp
        launcher/ServerProcess.cpp
        launcher/StopEvent.cpp
    )
    target_link_libraries(securenote_integration PRIVATE securenote_note_codec Qt6::Network OpenSSL::Crypto
        unofficial-sodium::sodium GTest::gtest securenote_lan)
    add_dependencies(securenote_integration SecureNote)
    add_test(NAME securenote_integration COMMAND securenote_integration $<TARGET_FILE:SecureNote>)
    set_tests_properties(securenote_integration PROPERTIES TIMEOUT 120)
endif()
