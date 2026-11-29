# Settings: every setting declared once in the field tables, described for the web server's
# settings layer (which reads and writes settings.toml), and changed by name.

add_library(pianolab_settings
    src/editing.cpp
    src/settings.cpp
)
add_library(pianolab::settings ALIAS pianolab_settings)
target_include_directories(pianolab_settings PUBLIC include)
target_link_libraries(pianolab_settings PUBLIC pianolab::engine_core pianolab::models)
pianolab_set_warnings(pianolab_settings)

pianolab_add_tests(pianolab_settings_tests
    SOURCES tests/settings_tests.cpp
    LINK pianolab::settings
)
