file(GLOB_RECURSE LIBS_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/Sources/*.c
    ${CMAKE_CURRENT_LIST_DIR}/Sources/*.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/*.c
    ${CMAKE_CURRENT_LIST_DIR}/Source/*.cpp
)

set(LIBS_INCLUDE_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/Header
)

# Use the native FIT writer from the same SDK revision as the encoder.
set(RUN_LIBS "$ENV{UNA_SDK}/Examples/Apps/RunLVGL/Software/Libs")
list(APPEND LIBS_SOURCES "${RUN_LIBS}/Sources/ActivityWriter.cpp")
list(APPEND LIBS_INCLUDE_DIRS "${RUN_LIBS}/Header")
