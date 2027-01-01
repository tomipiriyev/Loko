function(defver_parse app_version_string)
    # Use a regular expression to parse the version string
    string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$" _match ${app_version_string})

            # Define global definitions for the version numbers
    set(APP_VERSION_MAJOR 0 PARENT_SCOPE)
    set(APP_VERSION_MINOR 0 PARENT_SCOPE)
    set(APP_VERSION_PATCH 0 PARENT_SCOPE)
    set(APP_VERSION_STRING "" PARENT_SCOPE)

    # Check if the match was successful
    if (_match)
        # Extract the major, minor, and patch numbers
        string(REGEX REPLACE "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$" "\\1" APP_VERSION_MAJOR ${app_version_string})
        string(REGEX REPLACE "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$" "\\2" APP_VERSION_MINOR ${app_version_string})
        string(REGEX REPLACE "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$" "\\3" APP_VERSION_PATCH ${app_version_string})

        # Set the version variables in the parent scope
        set(APP_VERSION_MAJOR ${APP_VERSION_MAJOR} PARENT_SCOPE)
        set(APP_VERSION_MINOR ${APP_VERSION_MINOR} PARENT_SCOPE)
        set(APP_VERSION_PATCH ${APP_VERSION_PATCH} PARENT_SCOPE)

        # Define global definitions for the version numbers

    else()
        message(WARNING "Invalid version string format [${app_version_string}]. Expected format: X.Y.Z")
    endif()

    set (APP_VERSION_STRING "${APP_VERSION_MAJOR}.${APP_VERSION_MINOR}.${APP_VERSION_PATCH}" PARENT_SCOPE)
endfunction()

function(defver_add_compile_definitions patch_offset app_version_string)
    defver_parse(${app_version_string})

    math(EXPR APP_VERSION_PATCH "${APP_VERSION_PATCH}+${patch_offset}")

    message(STATUS "APP_VERSION_MAJOR=${APP_VERSION_MAJOR}")
    message(STATUS "APP_VERSION_MINOR=${APP_VERSION_MINOR}")
    message(STATUS "APP_VERSION_PATCH=${APP_VERSION_PATCH}")
    set(APP_VERSION_STRING "${APP_VERSION_MAJOR}.${APP_VERSION_MINOR}.${APP_VERSION_PATCH}")
    message(STATUS "APP_VERSION_STRING=${APP_VERSION_STRING}")
    add_compile_definitions(
        APP_VERSION_MAJOR=${APP_VERSION_MAJOR}
        APP_VERSION_MINOR=${APP_VERSION_MINOR}
        APP_VERSION_PATCH=${APP_VERSION_PATCH}
        APP_VERSION_STRING=${APP_VERSION_STRING}
    )
endfunction()

function(defver_generate_header app_version_string patch_offset HEADER_FILE)
    defver_parse(${app_version_string})

    math(EXPR APP_VERSION_PATCH "${APP_VERSION_PATCH}+${patch_offset}")

    message(STATUS "APP_VERSION_MAJOR=${APP_VERSION_MAJOR}")
    message(STATUS "APP_VERSION_MINOR=${APP_VERSION_MINOR}")
    message(STATUS "APP_VERSION_PATCH=${APP_VERSION_PATCH}")
    set(APP_VERSION_STRING "${APP_VERSION_MAJOR}.${APP_VERSION_MINOR}.${APP_VERSION_PATCH}")
    message(STATUS "APP_VERSION_STRING=${APP_VERSION_STRING}")
    file(WRITE ${HEADER_FILE} "#define APP_VERSION_MAJOR ${APP_VERSION_MAJOR}\n")
    file(APPEND ${HEADER_FILE} "#define APP_VERSION_MINOR ${APP_VERSION_MINOR}\n")
    file(APPEND ${HEADER_FILE} "#define APP_VERSION_PATCH ${APP_VERSION_PATCH}\n")
    file(APPEND ${HEADER_FILE} "#define APP_VERSION_STRING \"${APP_VERSION_STRING}\"\n")
endfunction()
