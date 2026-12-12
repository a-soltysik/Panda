panda_add_test(panda_unit_physics unit
    SOURCES FixedStepAccumulator.cpp PhysicsWorld.cpp
    LIBRARIES Panda::Physics)

if(TARGET Panda::PhysicsScene)
    target_sources(panda_unit_physics PRIVATE SceneBinding.cpp)
    target_link_libraries(panda_unit_physics PRIVATE Panda::PhysicsScene)
endif()
