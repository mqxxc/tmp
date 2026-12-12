cmake_minimum_required(VERSION 3.10)
project(gzcam_app VERSION 1.0.0 LANGUAGES CXX)

#源码内容
FILE (GLOB_RECURSE FILE_INCLUDE CONFIGURE_DEPENDS include/*.h include/*.hpp)
FILE (GLOB_RECURSE FILE_SRC CONFIGURE_DEPENDS src/*.cpp)

add_executable(${PROJECT_NAME}
    ${FILE_INCLUDE}
    ${FILE_SRC}
)

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_14)

if(Linux)
    find_package(Threads REQUIRED)
    target_link_libraries(gzapp_core PUBLIC Threads::Threads)
    target_compile_options(gzcam-app PRIVATE -Wall -Wextra -Wpedantic)
endif()
