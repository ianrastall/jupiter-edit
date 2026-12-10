titania_add_app(app
    OUTPUT_NAME JupiterEdit
    DISPLAY_NAME "JupiterEdit"
    ICON resources/app.ico
    SOURCES main.cpp main_window.cpp main_window.hpp
)
target_link_libraries(app PRIVATE viewmodels jupiter::editor)
