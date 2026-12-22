add_executable(bone_shape_test BoneShapeTest.cpp)
target_link_libraries(bone_shape_test PRIVATE core Qt::Core Qt::Gui)
add_test(NAME bone_shape_test COMMAND bone_shape_test)
