liteide_library(liteeditor MODULE
    liteeditor/liteeditorplugin.cpp liteeditor/liteeditor.cpp liteeditor/liteeditorfile.cpp
    liteeditor/liteeditorfilefactory.cpp liteeditor/liteeditoroption.cpp
    liteeditor/liteeditoroptionfactory.cpp liteeditor/liteeditorwidgetbase.cpp
    liteeditor/liteeditorwidget.cpp liteeditor/litecompleter.cpp
    liteeditor/litewordcompleter.cpp liteeditor/liteeditormark.cpp
    liteeditor/highlightermanager.cpp liteeditor/katehighlighterfactory.cpp
    liteeditor/codecompleter.cpp liteeditor/functiontooltip.cpp liteeditor/faketooltip.cpp
    liteeditor/snippetapi.cpp liteeditor/wordapi.cpp liteeditor/editorapimanager.cpp
    liteeditor/katetextlexer.cpp liteeditor/liteeditorplugin.h liteeditor/liteeditor_global.h
    liteeditor/liteeditor.h liteeditor/liteeditorfile.h liteeditor/liteeditorfilefactory.h
    liteeditor/liteeditoroption.h liteeditor/liteeditoroptionfactory.h
    liteeditor/liteeditorwidgetbase.h liteeditor/liteeditorwidget.h liteeditor/litecompleter.h
    liteeditor/litewordcompleter.h liteeditor/liteeditormark.h liteeditor/highlightermanager.h
    liteeditor/katehighlighterfactory.h liteeditor/codecompleter.h liteeditor/functiontooltip.h
    liteeditor/faketooltip.h liteeditor/snippetapi.h liteeditor/wordapi.h
    liteeditor/editorapimanager.h liteeditor/katetextlexer.h liteeditor/liteeditoroption.ui
    liteeditor/liteeditor.qrc
)
target_compile_definitions(liteeditor PRIVATE LITEEDITOR_LIBRARY)
target_link_libraries(liteeditor PRIVATE
    liteapi liteeditorapi quickopenapi extension mimetype colorstyle editorutil folderview
    navigate qtctexteditor qtc_editutil treemodelcompleter elidedlabel Qt6::Core5Compat Qt6::PrintSupport
)

liteide_library(litefind MODULE
    litefind/litefindplugin.cpp litefind/filesearch.cpp litefind/findeditor.cpp
    litefind/filesearchmanager.cpp litefind/replacedocument.cpp litefind/litefindplugin.h
    litefind/litefind_global.h litefind/filesearch.h litefind/findeditor.h
    litefind/filesearchmanager.h litefind/replacedocument.h
)
target_compile_definitions(litefind PRIVATE LITEFIND_LIBRARY)
target_link_libraries(litefind PRIVATE liteapi litefindapi textoutput qtc_searchresult)

liteide_library(quickopen MODULE
    quickopen/quickopenplugin.cpp quickopen/quickopenwidget.cpp quickopen/quickopenmanager.cpp
    quickopen/quickopenfiles.cpp quickopen/quickopenlines.cpp quickopen/quickopenhelp.cpp
    quickopen/quickopeneditor.cpp quickopen/quickopenmimetype.cpp quickopen/quickopenoption.cpp
    quickopen/quickopenoptionfactory.cpp quickopen/quickopenaction.cpp
    quickopen/quickopenfolder.cpp quickopen/quickopenfilesystem.cpp quickopen/quickopenplugin.h
    quickopen/quickopen_global.h quickopen/quickopenwidget.h quickopen/quickopenmanager.h
    quickopen/quickopenfiles.h quickopen/quickopenlines.h quickopen/quickopenhelp.h
    quickopen/quickopeneditor.h quickopen/quickopenmimetype.h quickopen/quickopenoption.h
    quickopen/quickopenoptionfactory.h quickopen/quickopenaction.h quickopen/quickopenfolder.h
    quickopen/quickopenfilesystem.h quickopen/quickopenoption.ui
)
target_compile_definitions(quickopen PRIVATE QUICKOPEN_LIBRARY)
target_link_libraries(quickopen PRIVATE liteapi quickopenapi fileutil folderview qtc_editutil)

liteide_library(litebuild MODULE
    litebuild/litebuildplugin.cpp litebuild/litebuild.cpp litebuild/build.cpp
    litebuild/buildmanager.cpp litebuild/litebuildoptionfactory.cpp
    litebuild/litebuildoption.cpp litebuild/buildconfigdialog.cpp litebuild/litebuildplugin.h
    litebuild/litebuild_global.h litebuild/litebuild.h litebuild/build.h
    litebuild/buildmanager.h litebuild/litebuildoptionfactory.h litebuild/litebuildoption.h
    litebuild/buildconfigdialog.h litebuild/litebuild.qrc litebuild/litebuildoption.ui
    litebuild/buildconfigdialog.ui
)
target_compile_definitions(litebuild PRIVATE LITEBUILD_LIBRARY)
target_link_libraries(litebuild PRIVATE
    liteapi liteenvapi litebuildapi golangdocapi elidedlabel fileutil processex textoutput
    colorstyle Qt6::Core5Compat
)

liteide_library(litetty MODULE
    litetty/sockettty.cpp litetty/sockettty.h litetty/litettyplugin.cpp litetty/litetty.cpp
    litetty/litettyplugin.h litetty/litetty_global.h litetty/litetty.h
)
target_compile_definitions(litetty PRIVATE LITETTY_LIBRARY)
target_link_libraries(litetty PRIVATE liteapi litettyapi Qt6::Network)
if(UNIX)
    target_sources(litetty PRIVATE litetty/fifotty.cpp litetty/fifotty.h)
endif()

liteide_library(litedebug MODULE
    litedebug/litedebugplugin.cpp litedebug/debugmanager.cpp litedebug/debugwidget.cpp
    litedebug/litedebug.cpp litedebug/litedebugoptionfactory.cpp litedebug/litedebugoption.cpp
    litedebug/selectexternaldialog.cpp litedebug/litedebugplugin.h litedebug/litedebug_global.h
    litedebug/debugmanager.h litedebug/debugwidget.h litedebug/litedebug.h
    litedebug/litedebugoptionfactory.h litedebug/litedebugoption.h
    litedebug/selectexternaldialog.h litedebug/litedebug.qrc litedebug/litedebugoption.ui
    litedebug/selectexternaldialog.ui
)
target_compile_definitions(litedebug PRIVATE LITEDEBUG_LIBRARY)
target_link_libraries(litedebug PRIVATE
    liteapi litedebugapi litebuildapi fileutil textoutput colorstyle symboltreeview
)

liteide_library(dlvdebugger MODULE
    dlvdebugger/dlvdebuggerplugin.cpp dlvdebugger/dlvrpcdebugger.cpp
    dlvdebugger/dlvdebuggeroptionfactory.cpp dlvdebugger/dlvdebuggeroption.cpp
    dlvdebugger/dlvdebuggerplugin.h dlvdebugger/dlvdebugger_global.h
    dlvdebugger/dlvrpcdebugger.h dlvdebugger/dlvdebuggeroptionfactory.h
    dlvdebugger/dlvdebuggeroption.h dlvdebugger/dlvdebuggeroption.ui
)
target_compile_definitions(dlvdebugger PRIVATE GDBDEBUGER_LIBRARY)
target_link_libraries(dlvdebugger PRIVATE
    liteapi litedebugapi fileutil processex qtcgdbmi dlvclient
)

liteide_library(terminal MODULE
    terminal/terminalplugin.cpp terminal/terminal.cpp terminal/terminaloption.cpp
    terminal/terminaloptionfactory.cpp terminal/terminalplugin.h terminal/terminal.h
    terminal/terminal_global.h terminal/terminaloption.h terminal/terminaloptionfactory.h
    terminal/terminaloption.ui
)
target_compile_definitions(terminal PRIVATE TERMINAL_LIBRARY)
target_link_libraries(terminal PRIVATE liteapi terminalapi vtermwidget tabwidget)

liteide_library(gopls MODULE
    gopls/goplsplugin.cpp gopls/goplsclient.cpp gopls/goplssearchresults.cpp
    gopls/goplsoption.cpp gopls/goplsoptionfactory.cpp gopls/golangsymbol.cpp
    gopls/golangastoption.cpp gopls/golangastoptionfactory.cpp gopls/goplsplugin.h
    gopls/goplsclient.h gopls/goplssearchresults.h gopls/gopls_global.h gopls/goplsoption.h
    gopls/goplsoptionfactory.h gopls/gosymbolicon.h gopls/golangsymbol.h gopls/golangastoption.h
    gopls/golangastoptionfactory.h gopls/goplsoption.ui gopls/golangastoption.ui
    gopls/gosymbolicons.qrc
)
target_link_libraries(gopls PRIVATE
    liteapi liteenvapi quickopenapi liteeditorapi litefindapi fileutil
)

liteide_library(golangfmt MODULE
    golangfmt/golangfmtplugin.cpp golangfmt/golangfmt.cpp golangfmt/golangfmtoptionfactory.cpp
    golangfmt/golangfmtoption.cpp golangfmt/golangfmtplugin.h golangfmt/golangfmt_global.h
    golangfmt/golangfmt.h golangfmt/golangfmtoptionfactory.h golangfmt/golangfmtoption.h
    golangfmt/golangfmt.qrc golangfmt/golangfmtoption.ui
)
target_compile_definitions(golangfmt PRIVATE GOLANGFMT_LIBRARY)
target_link_libraries(golangfmt PRIVATE liteapi liteenvapi fileutil processex diff_match_pitch)

liteide_library(golangedit MODULE
    golangedit/golangeditplugin.cpp golangedit/golangedit.cpp golangedit/golanghighlighter.cpp
    golangedit/golanghighlighterfactory.cpp golangedit/golangtextlexer.cpp
    golangedit/golangeditoption.cpp golangedit/golangeditoptionfactory.cpp
    golangedit/goaddtagsdialog.cpp golangedit/goremovetagsdialog.cpp
    golangedit/golangeditplugin.h golangedit/golangedit_global.h golangedit/golangedit.h
    golangedit/golanghighlighter.h golangedit/golanghighlighterfactory.h
    golangedit/golangtextlexer.h golangedit/golangeditoption.h
    golangedit/golangeditoptionfactory.h golangedit/goaddtagsdialog.h
    golangedit/goremovetagsdialog.h golangedit/golangeditoption.ui golangedit/goaddtagsdialog.ui
    golangedit/goremovetagsdialog.ui
)
target_compile_definitions(golangedit PRIVATE GOLANGEDIT_LIBRARY)
target_link_libraries(golangedit PRIVATE
    liteapi liteenvapi liteeditorapi processex fileutil colorstyle qtctexteditor cplusplus
)

liteide_library(golangdoc MODULE
    golangdoc/golangdocplugin.cpp golangdoc/golangdoc.cpp golangdoc/golangdocplugin.h
    golangdoc/golangdoc_global.h golangdoc/golangdoc.h
)
target_compile_definitions(golangdoc PRIVATE GOLANGDOC_LIBRARY)
target_link_libraries(golangdoc PRIVATE
    liteapi liteenvapi golangdocapi liteeditorapi documentbrowser fileutil processex htmlutil
    golangapi qtc_editutil Qt6::Xml
)

liteide_library(markdown MODULE
    markdown/markdownplugin.cpp markdown/markdownedit.cpp markdown/markdownbatchbrowser.cpp
    markdown/markdownplugin.h markdown/markdown_global.h markdown/markdownedit.h
    markdown/markdownbatchbrowser.h markdown/markdown.qrc markdown/markdownbatchwidget.ui
)
target_compile_definitions(markdown PRIVATE MARKDOWN_LIBRARY)
target_link_libraries(markdown PRIVATE liteapi cmark Qt6::PrintSupport)

liteide_library(jsonedit MODULE
    jsonedit/jsoneditplugin.cpp jsonedit/jsonedit.cpp jsonedit/jsoneditplugin.h
    jsonedit/jsonedit_global.h jsonedit/jsonedit.h
)
target_compile_definitions(jsonedit PRIVATE JSONEDIT_LIBRARY)
target_link_libraries(jsonedit PRIVATE liteapi editorutil)

liteide_library(imageeditor MODULE
    imageeditor/imageeditor.cpp imageeditor/imageeditorfactory.cpp
    imageeditor/imageeditorfile.cpp imageeditor/imageeditorplugin.cpp
    imageeditor/imageeditorwidget.cpp imageeditor/imageeditor.h imageeditor/imageeditor_global.h
    imageeditor/imageeditorfactory.h imageeditor/imageeditorfile.h
    imageeditor/imageeditorplugin.h imageeditor/imageeditorwidget.h imageeditor/imageeditor.qrc
)
target_compile_definitions(imageeditor PRIVATE IMAGEEDITOR_LIBRARY)
target_link_libraries(imageeditor PRIVATE liteapi mimetype navigate)
if(TARGET Qt6::SvgWidgets)
    target_link_libraries(imageeditor PRIVATE Qt6::SvgWidgets)
else()
    target_compile_definitions(imageeditor PRIVATE QT_NO_SVG)
endif()

liteide_library(welcome MODULE
    welcome/welcomeplugin.cpp welcome/welcomebrowser.cpp welcome/litedoc.cpp
    welcome/welcomeplugin.h welcome/welcome_global.h welcome/welcomebrowser.h welcome/litedoc.h
)
target_compile_definitions(welcome PRIVATE WELCOME_LIBRARY)
target_link_libraries(welcome PRIVATE liteapi cmark elidedlabel documentbrowser htmlutil)

set(manifest "${CMAKE_CURRENT_SOURCE_DIR}/components.list")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
file(STRINGS "${manifest}" components)
get_property(component_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
list(SORT component_targets)
list(FILTER components EXCLUDE REGEX "^$")
set(sorted_components "${components}")
list(SORT sorted_components)
if(NOT sorted_components STREQUAL component_targets)
    message(FATAL_ERROR "CMake component targets must match components.list.")
endif()
foreach(component IN LISTS components)
    liteide_plugin_output(${component} "${ide_plugins}")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_target_properties(${component} PROPERTIES BUILD_RPATH "$ORIGIN/../..")
    endif()
endforeach()
add_dependencies(liteide ${components})
