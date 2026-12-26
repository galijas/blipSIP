find_package(Qt6 REQUIRED COMPONENTS Test)

qt_add_executable(test_config test_config.cpp)
target_link_libraries(test_config PRIVATE blipcore Qt6::Test)
add_test(NAME config COMMAND test_config)

# These need the local Asterisk: dev/asterisk/run.sh start
# Every case uses its own extensions, so "ctest -j" can run them side by side.
qt_add_executable(test_sip test_sip.cpp)
target_link_libraries(test_sip PRIVATE blipcore Qt6::Test)
target_compile_definitions(test_sip PRIVATE
  ASTERISK_SH="${PROJECT_SOURCE_DIR}/dev/asterisk/run.sh")
foreach(case registersUdp registersTcp registersTls wrongSecret unreachableServer callAndHangup
             rejectAndCancel failureReasons echoAudio muting dtmfRfc2833 dtmfSipInfo encryptedCall
             autoAnswer sameExtensionTwice onlySelectedHasAudio modesAndShutdown sipLog plainAudioOverUdp callFromAll manyPhones)
  add_test(NAME sip.${case} COMMAND test_sip ${case})
endforeach()

qt_add_executable(test_ui test_ui.cpp)
target_link_libraries(test_ui PRIVATE blipcore Qt6::Test)
add_test(NAME ui COMMAND test_ui)

get_property(all DIRECTORY PROPERTY TESTS)
set_tests_properties(${all} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen TIMEOUT 60)
