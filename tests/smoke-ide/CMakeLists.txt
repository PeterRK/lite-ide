liteide_library(liteide_smoke MODULE smoke-ide.cpp assistant.cpp rpc.cpp)
target_link_libraries(liteide_smoke PRIVATE liteapi liteenvapi litefindapi litedebugapi qjsonrpc vtermwidget fileutil ${CMAKE_DL_LIBS})
liteide_plugin_output(liteide_smoke "${build_output}/smoke-ide/plugin")
