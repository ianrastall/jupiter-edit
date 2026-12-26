cmake_minimum_required(VERSION 3.28)
project(Jupiter VERSION 0.8.0 LANGUAGES C CXX)

# titania-ui at a pinned tag from GitHub. Set FETCHCONTENT_SOURCE_DIR_TITANIA_UI in a
# user preset to build against a working copy instead. SOURCE_SUBDIR only populates it here, so the
# build conventions can be loaded before the library is added.
include(FetchContent)
set(TITANIA_UI_REPOSITORY "https://github.com/ianrastall/titania-ui.git" CACHE STRING "titania-ui Git repository")
FetchContent_Declare(titania_ui
    GIT_REPOSITORY "${TITANIA_UI_REPOSITORY}"
    GIT_TAG v0.7.0
    SOURCE_SUBDIR cmake
)
FetchContent_MakeAvailable(titania_ui)
include("${titania_ui_SOURCE_DIR}/cmake/TitaniaBuild.cmake")
titania_configure_project(QT_COMPONENTS Concurrent Network)
include(CTest)

# jupiter-shared at a pinned tag: the Rust document core, the document view model and the Scintilla
# source editor (D:\titania\jupiter-shared\docs\plan.md). Set FETCHCONTENT_SOURCE_DIR_JUPITER_SHARED
# to build against a working copy instead.
set(JUPITER_SHARED_REPOSITORY "https://github.com/ianrastall/jupiter-shared.git" CACHE STRING "jupiter-shared Git repository")
FetchContent_Declare(jupiter_shared
    GIT_REPOSITORY "${JUPITER_SHARED_REPOSITORY}"
    GIT_TAG v0.2.0
)
FetchContent_MakeAvailable(jupiter_shared)

add_subdirectory(core)
add_subdirectory(core_c)
add_subdirectory(cli)

if(TITANIA_BUILD_GUI)
    add_subdirectory("${titania_ui_SOURCE_DIR}" "${titania_ui_BINARY_DIR}")
    add_subdirectory(viewmodels)
    add_subdirectory(app)
endif()

if(BUILD_TESTING)
    find_package(Catch2 3 CONFIG REQUIRED)
    add_subdirectory(tests)
endif()
