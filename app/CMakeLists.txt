titania_add_app(app
    OUTPUT_NAME Jupiter
    DISPLAY_NAME "Jupiter"
    ICON resources/app.ico
    SOURCES macros.cpp macro_engine.hpp macro_engine.cpp column_editor.cpp panes.cpp navigation.cpp search_panel.cpp tab_commands.cpp session_check.cpp editor_session.hpp editor_session.cpp editor_commands.cpp tool_page.cpp tool_page.hpp utilities.cpp utilities.hpp main.cpp main_window.cpp main_window.hpp
)
target_link_libraries(app PRIVATE viewmodels jupiter::editor)

# Use the pinned WebView2 loader, with a local NuGet cache or a restored SDK.
set(WEBVIEW2_ROOT "D:/lang/dotnet/nuget/packages/microsoft.web.webview2/1.0.4314.35" CACHE PATH "Microsoft.Web.WebView2 SDK")
set(WV "${WEBVIEW2_ROOT}/build/native")
target_include_directories(app SYSTEM PRIVATE "${WV}/include")
target_link_libraries(app PRIVATE Qt6::Network Qt6::Concurrent jupiter::lexilla "${WV}/x64/WebView2Loader.dll.lib" ole32)
set(TEXT_UTILS_SITE "D:/jupiter/text-utils" CACHE PATH "Text Utilities source with npm dependencies installed")
set(bundle "${PROJECT_SOURCE_DIR}/build/text-utils")
find_program(NODE_COMMAND node REQUIRED)
add_custom_command(OUTPUT "${bundle}/content/catalogue.json"
    COMMAND "${NODE_COMMAND}" "${PROJECT_SOURCE_DIR}/text-utils/pack.mjs" "${TEXT_UTILS_SITE}" "${bundle}"
    DEPENDS ../text-utils/pack.mjs ../text-utils/desktop.ts "${TEXT_UTILS_SITE}/src/data/tools.ts"
    VERBATIM)
add_custom_target(bundle_tools DEPENDS "${bundle}/content/catalogue.json")
add_dependencies(app bundle_tools)
add_custom_command(TARGET app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${bundle}/content" "$<TARGET_FILE_DIR:app>/text-utils"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WV}/x64/WebView2Loader.dll" "$<TARGET_FILE_DIR:app>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WEBVIEW2_ROOT}/LICENSE.txt" "$<TARGET_FILE_DIR:app>/text-utils/WebView2-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WEBVIEW2_ROOT}/NOTICE.txt" "$<TARGET_FILE_DIR:app>/text-utils/WebView2-NOTICE.txt"
    VERBATIM)
