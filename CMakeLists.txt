cmake_minimum_required(VERSION 3.11.0)
PROJECT (df-ai)

execute_process(COMMAND ${GIT_EXECUTABLE} describe --tags --abbrev=8 --long
    WORKING_DIRECTORY "${df-ai_SOURCE_DIR}"
    OUTPUT_VARIABLE DF_AI_GIT_DESCRIPTION)
execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse HEAD
    WORKING_DIRECTORY "${df-ai_SOURCE_DIR}"
    OUTPUT_VARIABLE DF_AI_GIT_COMMIT)
execute_process(COMMAND ${GIT_EXECUTABLE} describe --tags --abbrev=8 --exact-match
    WORKING_DIRECTORY "${df-ai_SOURCE_DIR}"
    RESULT_VARIABLE DF_AI_GIT_TAGGED_RESULT
    OUTPUT_QUIET ERROR_QUIET)

set(git_describe_tmp_h ${df-ai_SOURCE_DIR}/df-ai-git-describe.tmp.h)
set(git_describe_h ${df-ai_SOURCE_DIR}/df-ai-git-describe.h)

file(WRITE ${git_describe_tmp_h} "")

macro(git_describe_definition var)
    string(STRIP "${${var}}" GIT_DEF_VALUE)
    file(APPEND ${git_describe_tmp_h} "#define ${var} \"${GIT_DEF_VALUE}\"\n")
endmacro()

git_describe_definition(DF_AI_GIT_DESCRIPTION)
git_describe_definition(DF_AI_GIT_COMMIT)
if(${DF_AI_GIT_TAGGED_RESULT} EQUAL 0)
    file(APPEND ${git_describe_tmp_h} "#define DF_AI_GIT_TAGGED\n")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${git_describe_tmp_h} ${git_describe_h})

SET(PROJECT_SRCS
    df-ai.cpp
    ai.cpp
    ai.h
    camera.cpp
    camera.h
    config.cpp
    config.h
    debug.h
    plan.cpp
    plan.h
    plan_task.cpp
    plan_find.cpp
    plan_construct.cpp
    plan_assign.cpp
    plan_manager.cpp
    plan_setup.cpp
    plan_setup.h
    plan_setup_blueprint.cpp
    plan_persist.cpp
    plan_priorities.h
    military.cpp
    pause.cpp
    population.cpp
    population.h
    population_military.cpp
    trade_manager.cpp
    stocks.cpp
    stocks.h
    stocks_update.cpp
    stocks_farm.cpp
    stocks_manager.cpp
    stocks_trees.cpp
    stocks_trade.cpp
    room.cpp
    room.h
    blueprint.cpp
    blueprint_room.cpp
    blueprint_template.cpp
    blueprint_furniture.cpp
    blueprint_merge.cpp
    blueprint.h
    blueprint_json.cpp
    watch.h
    variable_string.cpp
    variable_string.h
    dfhack_shared.h
    df-ai-git-describe.h
)

IF("${DFHACK_BUILD_ARCH}" STREQUAL "32")
    set(CMAKE_CXX_COMPILER_ARCHITECTURE_ID X86)
    set(CMAKE_SIZEOF_VOID_P 4)
else()
    set(CMAKE_CXX_COMPILER_ARCHITECTURE_ID x64)
    set(CMAKE_SIZEOF_VOID_P 8)
endif()

SET(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -DDFAI_RELEASE")

DFHACK_PLUGIN(df-ai ${PROJECT_SRCS} LINK_LIBRARIES jsoncpp_static COMPILE_FLAGS_GCC "-Wall -Wextra -Werror -Wno-unused-parameter" COMPILE_FLAGS_MSVC "/W3 /WX")

INSTALL(DIRECTORY rooms/ DESTINATION df-ai-blueprints/rooms FILES_MATCHING PATTERN "*.json")
INSTALL(DIRECTORY plans/ DESTINATION df-ai-blueprints/plans FILES_MATCHING PATTERN "*.json")
