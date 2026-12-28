cmake_minimum_required(VERSION 3.16)
project(graph_drawing VERSION 0.0.1 LANGUAGES CXX)

option(GD_ENABLE_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

find_package(nlohmann_json CONFIG REQUIRED)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
	set_source_files_properties(src/spaces/SphericalSpace.cpp PROPERTIES COMPILE_OPTIONS "-fno-fast-math;-ffp-contract=off")
endif()

add_executable(graph_drawing ${SOURCES})

target_include_directories(graph_drawing PRIVATE src src/core)

target_compile_features(graph_drawing PRIVATE cxx_std_17)
target_link_libraries(graph_drawing PRIVATE nlohmann_json::nlohmann_json)

target_compile_options(graph_drawing PRIVATE
	-Wall
	-Wextra
	-Wpedantic
)

if(GD_ENABLE_SANITIZERS)
	target_compile_options(graph_drawing PRIVATE
		-fsanitize=address,undefined
		-fno-omit-frame-pointer
	)
	target_link_options(graph_drawing PRIVATE
		-fsanitize=address,undefined
	)
endif()

include(CTest)
if(BUILD_TESTING)
	add_executable(space_transport_test tests/space_transport.cpp
		src/layouts/FaRProblem.cpp src/core/Graph.cpp src/io/Config.cpp
		src/borderPolicy/BorderPolicy.cpp src/borderPolicy/PolyBorderPolicy.cpp
		src/spaces/Space.cpp src/spaces/EuclideanSpace.cpp src/spaces/HyperbolicSpace.cpp
		src/spaces/PoincareSpace.cpp src/spaces/KleinSpace.cpp src/spaces/SphericalSpace.cpp)
	target_include_directories(space_transport_test PRIVATE src src/core)
	target_compile_features(space_transport_test PRIVATE cxx_std_17)
	add_test(NAME space_transport COMMAND space_transport_test)

	set(SPHERICAL_TEST_SOURCES ${SOURCES})
	list(REMOVE_ITEM SPHERICAL_TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/app/artist.cpp")
	add_executable(spherical_space_test tests/spherical_space.cpp ${SPHERICAL_TEST_SOURCES})
	target_include_directories(spherical_space_test PRIVATE src src/core)
	target_compile_features(spherical_space_test PRIVATE cxx_std_17)
	target_link_libraries(spherical_space_test PRIVATE nlohmann_json::nlohmann_json)
	add_test(NAME spherical_space COMMAND spherical_space_test)
endif()
