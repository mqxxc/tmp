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

if(UNIX)
    message("linux")
    find_package(Threads REQUIRED)
    target_link_libraries(${PROJECT_NAME} PUBLIC 
        Threads::Threads
    )

    target_link_libraries(${PROJECT_NAME} PRIVATE pthread)

    target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic)
endif()
