panda_add_component(panda_physics
    ALIAS Panda::Physics
    INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/physics"
    SOURCES PhysicsWorld.cpp FixedStepAccumulator.cpp Collision.cpp
    PUBLIC_HEADERS panda/physics/FixedStepAccumulator.hpp panda/physics/PhysicsWorld.hpp
    PRIVATE_HEADERS Collision.hpp PhysicsWorldState.hpp
    LIBRARIES PUBLIC panda_base glm::glm PRIVATE panda_base_internal)

if(TARGET Panda::Scene)
    panda_add_component(panda_physics_scene
        ALIAS Panda::PhysicsScene
        INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/physics"
        SOURCES SceneBinding.cpp
        PUBLIC_HEADERS panda/physics/SceneBinding.hpp
        LIBRARIES PUBLIC Panda::Physics Panda::Scene)
endif()
