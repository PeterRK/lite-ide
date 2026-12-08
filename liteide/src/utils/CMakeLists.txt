liteide_library(fileutil STATIC
    fileutil/fileutil.h fileutil/findfilesthread.h fileutil/fileutil.cpp
    fileutil/findfilesthread.cpp
)
if(WIN32)
    target_link_libraries(fileutil PRIVATE ole32 shell32)
elseif(APPLE)
    find_library(foundation Foundation REQUIRED)
    target_sources(fileutil PRIVATE fileutil/fileutil_mac.mm)
    target_link_libraries(fileutil PRIVATE "${foundation}")
endif()

liteide_library(mimetype STATIC
    mimetype/mimetype.h mimetype/mimetype.cpp
)

liteide_library(extension STATIC
    extension/extension.h extension/extension.cpp
)

liteide_library(textoutput STATIC
    textoutput/textoutput.h textoutput/terminaledit.h textoutput/textoutput.cpp
    textoutput/terminaledit.cpp
)
target_link_libraries(textoutput PRIVATE colorstyle)

liteide_library(symboltreeview STATIC
    symboltreeview/symboltreeview.h symboltreeview/symboltreeview.cpp
)

liteide_library(processex STATIC
    processex/processex.h processex/processex.cpp
)
if(WIN32)
    target_link_libraries(processex PRIVATE user32 shell32)
endif()

liteide_library(colorstyle STATIC
    colorstyle/colorstyle.cpp colorstyle/colorstyle.h
)

liteide_library(documentbrowser STATIC
    documentbrowser/documentbrowser.cpp documentbrowser/documentbrowser.h
)
target_link_libraries(documentbrowser PRIVATE docbrowserapi extension)

liteide_library(htmlutil STATIC
    htmlutil/htmlutil.cpp htmlutil/htmlutil.h
)
target_link_libraries(htmlutil PRIVATE Qt6::Xml)

liteide_library(golangapi STATIC
    golangapi/golangapi.cpp golangapi/golangapi.h
)
target_link_libraries(golangapi PRIVATE golangdocapi)

liteide_library(editorutil STATIC
    editorutil/editorutil.cpp editorutil/editorutil.h editorutil/difflib.h editorutil/libucd.h
    editorutil/checkdata.h
)
target_link_libraries(editorutil PRIVATE diff_match_pitch libucd)

liteide_library(textcodec STATIC
    textcodec/textcodec.h textcodec/textcodec.cpp
)
if(NOT WIN32)
    find_package(Iconv REQUIRED)
    target_link_libraries(textcodec PRIVATE Iconv::Iconv)
endif()

liteide_library(folderview STATIC
    folderview/folderview.cpp folderview/basefolderview.cpp folderview/folderlistview.cpp
    folderview/folderlistmodel.cpp folderview/filesystemmodelex.cpp folderview/folderdialog.cpp
    folderview/abstractmultiproxymodel.cpp folderview/dirsortfilterproxymodel.cpp
    folderview/multifoldermodel.cpp folderview/multiindexmodel.cpp
    folderview/multifolderview.cpp folderview/folderview.h folderview/basefoldeview.h
    folderview/folderlistview.h folderview/folderlistmodel.h folderview/filesystemmodelex.h
    folderview/folderdialog.h folderview/abstractmultiproxymodel_p.h
    folderview/abstractmultiproxymodel.h folderview/dirsortfilterproxymodel.h
    folderview/multifoldermodel.h folderview/multiindexmodel_p.h folderview/multiindexmodel.h
    folderview/multifolderview.h
)
target_link_libraries(folderview PRIVATE fileutil symboltreeview)

liteide_library(dlvclient STATIC
    dlvclient/dlvclient.h dlvclient/dlvtypes.h dlvclient/varianthelper.h dlvclient/dlvclient.cpp
    dlvclient/varianthelper.cpp
)
target_link_libraries(dlvclient PUBLIC qjsonrpc Qt6::Network)

liteide_library(navigate STATIC
    navigate/navigate.cpp navigate/navigate.h
)

liteide_library(tabwidget STATIC
    tabwidget/litetabwidget.cpp tabwidget/litetabwidget.h
)

liteide_library(vtermwidget STATIC
    vterm/vtermcolor.h vterm/vtermwidget.h vterm/vtermwidgetbase.h vterm/vtermwidget.cpp
    vterm/vtermwidgetbase.cpp
)
target_link_libraries(vtermwidget PRIVATE libvterm ptyqt)
