function(load_git_info)
    # Get the current branch name
    execute_process(
        COMMAND git rev-parse --abbrev-ref HEAD
        OUTPUT_VARIABLE GIT_BRANCH_NAME
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    set(GIT_BRANCH_NAME "${GIT_BRANCH_NAME}" PARENT_SCOPE)

    # Get the current commit hash
    execute_process(
        COMMAND git rev-parse HEAD
        OUTPUT_VARIABLE GIT_COMMIT_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    set(GIT_COMMIT_HASH "${GIT_COMMIT_HASH}" PARENT_SCOPE)

    # Get the date of the current commit
    execute_process(
        COMMAND git show -s --format=%ci HEAD
        OUTPUT_VARIABLE GIT_COMMIT_DATE
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    set(GIT_COMMIT_DATE "${GIT_COMMIT_DATE}" PARENT_SCOPE)

    # Get the author of the current commit
    execute_process(
        COMMAND git show -s --format=%an HEAD
        OUTPUT_VARIABLE GIT_COMMIT_AUTHOR
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    set(GIT_COMMIT_AUTHOR "${GIT_COMMIT_AUTHOR}" PARENT_SCOPE)

    # Get the commit message of the current commit
    execute_process(
        COMMAND git show -s --format=%s HEAD
        OUTPUT_VARIABLE GIT_COMMIT_MESSAGE
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    set(GIT_COMMIT_MESSAGE "${GIT_COMMIT_MESSAGE}" PARENT_SCOPE)

    # Get the last tag in x.y.z format, if not find set to 0.0.0
    execute_process(
        COMMAND git describe --tags  --abbrev=0  --match v*[0-9]*.*
        OUTPUT_VARIABLE GIT_LAST_TAG
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if ("${GIT_LAST_TAG}" STREQUAL "")
        message(WARNING "Git version not found, set to 0.0.0")
        set(GIT_LAST_TAG "0.0.0")
    endif()

    # Get the number of commits after the last tag
    execute_process(
        COMMAND git rev-list ${GIT_LAST_TAG}..HEAD --count
        OUTPUT_VARIABLE GIT_COMMITS_AFTER_LAST_TAG
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if("${GIT_COMMITS_AFTER_LAST_TAG}" STREQUAL "")
        set(GIT_COMMITS_AFTER_LAST_TAG "0")
    endif()
    set(GIT_COMMITS_AFTER_LAST_TAG "${GIT_COMMITS_AFTER_LAST_TAG}" PARENT_SCOPE)

    #remove v letter if exist
    string(REGEX REPLACE "^v" "" GIT_LAST_TAG "${GIT_LAST_TAG}")
    set(GIT_LAST_TAG "${GIT_LAST_TAG}" PARENT_SCOPE)

endfunction()


function(git_info_print)
    message(STATUS "GIT_BRANCH_NAME = ${GIT_BRANCH_NAME}")
    message(STATUS "GIT_COMMIT_HASH = ${GIT_COMMIT_HASH}")
    message(STATUS "GIT_COMMIT_DATE = ${GIT_COMMIT_DATE}")
    message(STATUS "GIT_COMMIT_AUTHOR = ${GIT_COMMIT_AUTHOR}")
    message(STATUS "GIT_COMMIT_MESSAGE = ${GIT_COMMIT_MESSAGE}")
    message(STATUS "GIT_LAST_TAG = ${GIT_LAST_TAG}")
    message(STATUS "GIT_COMMITS_AFTER_LAST_TAG = ${GIT_COMMITS_AFTER_LAST_TAG}")
endfunction()


function(git_info_add_compile_definitions)
    add_compile_definitions(GIT_COMMIT_MESSAGE="${GIT_COMMIT_MESSAGE}")
    add_compile_definitions(GIT_LAST_TAG="${GIT_LAST_TAG}")
    add_compile_definitions(GIT_COMMITS_AFTER_LAST_TAG="${GIT_COMMITS_AFTER_LAST_TAG}")
    add_compile_definitions(GIT_BRANCH_NAME="${GIT_BRANCH_NAME}")
    add_compile_definitions(GIT_COMMIT_HASH="${GIT_COMMIT_HASH}")
    add_compile_definitions(GIT_COMMIT_DATE="${GIT_COMMIT_DATE}")
    add_compile_definitions(GIT_COMMIT_AUTHOR="${GIT_COMMIT_AUTHOR}")
endfunction()

function(git_info_generate_header HEADER_FILE)
    file(WRITE ${HEADER_FILE} "#define GIT_BRANCH_NAME \"${GIT_BRANCH_NAME}\"\n")
    file(APPEND ${HEADER_FILE} "#define GIT_COMMIT_HASH \"${GIT_COMMIT_HASH}\"\n")
    file(APPEND ${HEADER_FILE} "#define GIT_COMMIT_DATE \"${GIT_COMMIT_DATE}\"\n")
    file(APPEND ${HEADER_FILE} "#define GIT_COMMIT_AUTHOR \"${GIT_COMMIT_AUTHOR}\"\n")
    file(APPEND ${HEADER_FILE} "#define GIT_COMMIT_MESSAGE \"${GIT_COMMIT_MESSAGE}\"\n")
    file(APPEND ${HEADER_FILE} "#define GIT_LAST_TAG \"${GIT_LAST_TAG}\"\n")
    file(APPEND ${HEADER_FILE} "#define GIT_COMMITS_AFTER_LAST_TAG \"${GIT_COMMITS_AFTER_LAST_TAG}\"\n")
endfunction()
