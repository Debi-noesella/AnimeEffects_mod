add_executable(bone_shape_test BoneShapeTest.cpp)
target_link_libraries(bone_shape_test PRIVATE core Qt::Core Qt::Gui)
add_test(NAME bone_shape_test COMMAND bone_shape_test)

add_executable(crash_reporter_test CrashReporterTest.cpp ../gui/CrashReporter.cpp)
target_include_directories(crash_reporter_test PRIVATE ..)
target_link_libraries(crash_reporter_test PRIVATE Qt::Core)
add_test(NAME crash_reporter_test COMMAND crash_reporter_test)

add_executable(dock_interaction_lock_test DockInteractionLockTest.cpp ../gui/DockInteractionLock.cpp)
target_include_directories(dock_interaction_lock_test PRIVATE ..)
target_link_libraries(dock_interaction_lock_test PRIVATE Qt::Widgets)
add_test(NAME dock_interaction_lock_test COMMAND dock_interaction_lock_test)
