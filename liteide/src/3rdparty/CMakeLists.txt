liteide_library(treemodelcompleter STATIC
    treemodelcompleter/treemodelcompleter.h treemodelcompleter/treemodelcompleter.cpp
)

liteide_library(qtctexteditor STATIC
    qtc_texteditor/texteditor_global.h qtc_texteditor/tabsettings.h
    qtc_texteditor/syntaxhighlighter.h qtc_texteditor/itexteditor.h
    qtc_texteditor/basetextdocumentlayout.h qtc_texteditor/generichighlighter/specificrules.h
    qtc_texteditor/generichighlighter/rule.h qtc_texteditor/generichighlighter/reuse.h
    qtc_texteditor/generichighlighter/progressdata.h
    qtc_texteditor/generichighlighter/keywordlist.h qtc_texteditor/generichighlighter/itemdata.h
    qtc_texteditor/generichighlighter/includerulesinstruction.h
    qtc_texteditor/generichighlighter/highlighterexception.h
    qtc_texteditor/generichighlighter/highlighter.h
    qtc_texteditor/generichighlighter/highlightdefinitionmetadata.h
    qtc_texteditor/generichighlighter/highlightdefinitionhandler.h
    qtc_texteditor/generichighlighter/highlightdefinition.h
    qtc_texteditor/generichighlighter/dynamicrule.h qtc_texteditor/generichighlighter/context.h
    qtc_texteditor/katehighlighter.h qtc_texteditor/generichighlighter/manager2.h
    qtc_texteditor/colorscheme.h qtc_texteditor/autocompleter.h
    qtc_texteditor/basetextblockselection.h qtc_texteditor/tabsettings.cpp
    qtc_texteditor/syntaxhighlighter.cpp qtc_texteditor/itexteditor.cpp
    qtc_texteditor/basetextdocumentlayout.cpp
    qtc_texteditor/generichighlighter/specificrules.cpp
    qtc_texteditor/generichighlighter/rule.cpp
    qtc_texteditor/generichighlighter/progressdata.cpp
    qtc_texteditor/generichighlighter/keywordlist.cpp
    qtc_texteditor/generichighlighter/itemdata.cpp
    qtc_texteditor/generichighlighter/includerulesinstruction.cpp
    qtc_texteditor/generichighlighter/highlighter.cpp
    qtc_texteditor/generichighlighter/highlightdefinitionmetadata.cpp
    qtc_texteditor/generichighlighter/highlightdefinitionhandler.cpp
    qtc_texteditor/generichighlighter/highlightdefinition.cpp
    qtc_texteditor/generichighlighter/dynamicrule.cpp
    qtc_texteditor/generichighlighter/context.cpp qtc_texteditor/katehighlighter.cpp
    qtc_texteditor/generichighlighter/manager2.cpp qtc_texteditor/colorscheme.cpp
    qtc_texteditor/autocompleter.cpp qtc_texteditor/basetextblockselection.cpp
)
target_compile_definitions(qtctexteditor PRIVATE TEXTEDITOR_LIBRARY)
target_link_libraries(qtctexteditor PRIVATE colorstyle Qt6::Core5Compat)
target_include_directories(qtctexteditor PRIVATE qtc_texteditor)

liteide_library(qtcgdbmi STATIC
    qtc_gdbmi/gdbmi.h qtc_gdbmi/gdbmi.cpp
)

liteide_library(qtc_editutil STATIC
    qtc_editutil/filterlineedit.h qtc_editutil/fancylineedit.h qtc_editutil/uncommentselection.h
    qtc_editutil/utils_global.h qtc_editutil/filterlineedit.cpp qtc_editutil/fancylineedit.cpp
    qtc_editutil/uncommentselection.cpp
)

liteide_library(qtc_searchresult STATIC
    qtc_searchresult/searchresultcolor.h qtc_searchresult/searchresulttreeitemdelegate.h
    qtc_searchresult/searchresulttreeitemroles.h qtc_searchresult/searchresulttreeitems.h
    qtc_searchresult/searchresulttreemodel.h qtc_searchresult/searchresulttreeview.h
    qtc_searchresult/searchresultitem.h qtc_searchresult/searchresultwidget.h
    qtc_searchresult/searchresulttreeitemdelegate.cpp qtc_searchresult/searchresulttreeitems.cpp
    qtc_searchresult/searchresulttreemodel.cpp qtc_searchresult/searchresulttreeview.cpp
    qtc_searchresult/searchresultwidget.cpp
)

liteide_library(elidedlabel STATIC
    elidedlabel/elidedlabel.h elidedlabel/elidedlabel.cpp
)

liteide_library(cplusplus STATIC
    cplusplus/cppassert.h cplusplus/Lexer.h cplusplus/SimpleLexer.h cplusplus/Token.h
    cplusplus/BackwardsScanner.h cplusplus/gopredecl.kwgen cplusplus/gokeyword.cpp
    cplusplus/gotypes.cpp cplusplus/Keywords.cpp cplusplus/Lexer.cpp cplusplus/SimpleLexer.cpp
    cplusplus/Token.cpp cplusplus/BackwardsScanner.cpp cplusplus/gopredecl.cpp
    cplusplus/gobuiltin.cpp
)

liteide_library(diff_match_pitch STATIC
    diff_match_patch/diff_match_patch.h diff_match_patch/diff_match_patch.cpp
)

liteide_library(qjsonrpc STATIC
    qjsonrpc/src/qjsonrpcservice_p.h qjsonrpc/src/qjsonrpcsocket_p.h
    qjsonrpc/src/qjsonrpcabstractserver_p.h qjsonrpc/src/qjsonrpcservicereply_p.h
    qjsonrpc/src/qjsonrpcmessage.h qjsonrpc/src/qjsonrpcservice.h qjsonrpc/src/qjsonrpcsocket.h
    qjsonrpc/src/qjsonrpcserviceprovider.h qjsonrpc/src/qjsonrpcabstractserver.h
    qjsonrpc/src/qjsonrpcglobal.h qjsonrpc/src/qjsonrpcservicereply.h
    qjsonrpc/src/qjsonrpcmetatype.h qjsonrpc/src/qjsonrpcmessage.cpp
    qjsonrpc/src/qjsonrpcservice.cpp qjsonrpc/src/qjsonrpcsocket.cpp
    qjsonrpc/src/qjsonrpcserviceprovider.cpp qjsonrpc/src/qjsonrpcabstractserver.cpp
    qjsonrpc/src/qjsonrpcservicereply.cpp
)
target_compile_definitions(qjsonrpc PUBLIC QJSONRPC_STATIC PRIVATE QJSONRPC_BUILD)
target_link_libraries(qjsonrpc PUBLIC Qt6::Network)
target_include_directories(qjsonrpc PRIVATE qjsonrpc/src)

liteide_library(libucd STATIC
    libucd/src/CharDistribution.cpp libucd/src/JpCntx.cpp libucd/src/LangBulgarianModel.cpp
    libucd/src/LangCyrillicModel.cpp libucd/src/LangCzechModel.cpp
    libucd/src/LangFinnishModel.cpp libucd/src/LangFrenchModel.cpp
    libucd/src/LangGermanModel.cpp libucd/src/LangGreekModel.cpp libucd/src/LangHebrewModel.cpp
    libucd/src/LangHungarianModel.cpp libucd/src/LangPolishModel.cpp
    libucd/src/LangSpanishModel.cpp libucd/src/LangSwedishModel.cpp libucd/src/LangThaiModel.cpp
    libucd/src/LangTurkishModel.cpp libucd/src/nsBig5Prober.cpp libucd/src/nsCharSetProber.cpp
    libucd/src/nsEscCharsetProber.cpp libucd/src/nsEscSM.cpp libucd/src/nsEUCJPProber.cpp
    libucd/src/nsEUCKRProber.cpp libucd/src/nsEUCTWProber.cpp libucd/src/nsGB2312Prober.cpp
    libucd/src/nsHebrewProber.cpp libucd/src/nsLatin1Prober.cpp libucd/src/nsMBCSGroupProber.cpp
    libucd/src/nsMBCSSM.cpp libucd/src/nsSBCharSetProber.cpp libucd/src/nsSBCSGroupProber.cpp
    libucd/src/nsSJISProber.cpp libucd/src/nsUniversalDetector.cpp libucd/src/nsUTF8Prober.cpp
    libucd/src/ucdapi.cpp libucd/src/CharDistribution.h libucd/src/JpCntx.h
    libucd/src/nsBig5Prober.h libucd/src/nsCharSetProber.h libucd/src/nsCodingStateMachine.h
    libucd/src/nscore.h libucd/src/nsDebug.h libucd/src/nsEscCharsetProber.h
    libucd/src/nsEUCJPProber.h libucd/src/nsEUCKRProber.h libucd/src/nsEUCTWProber.h
    libucd/src/nsGB2312Prober.h libucd/src/nsHebrewProber.h libucd/src/nsLatin1Prober.h
    libucd/src/nsMBCSGroupProber.h libucd/src/nsPkgInt.h libucd/src/nsSBCharSetProber.h
    libucd/src/nsSBCSGroupProber.h libucd/src/nsSJISProber.h libucd/src/nsUniversalDetector.h
    libucd/src/nsUTF8Prober.h libucd/src/prmem.h libucd/include/libucd.h
)

liteide_library(cmark STATIC
    cmark/libcmark.cpp cmark/src/arena.c cmark/src/blocks.c cmark/src/buffer.c cmark/src/cmark.c
    cmark/src/cmark_ctype.c cmark/src/commonmark.c cmark/src/footnotes.c
    cmark/src/houdini_href_e.c cmark/src/houdini_html_e.c cmark/src/houdini_html_u.c
    cmark/src/html.c cmark/src/inlines.c cmark/src/iterator.c cmark/src/latex.c
    cmark/src/linked_list.c cmark/src/man.c cmark/src/map.c cmark/src/node.c
    cmark/src/plaintext.c cmark/src/plugin.c cmark/src/references.c cmark/src/registry.c
    cmark/src/render.c cmark/src/scanners.c cmark/src/syntax_extension.c cmark/src/utf8.c
    cmark/src/xml.c cmark/extensions/autolink.c cmark/extensions/core-extensions.c
    cmark/extensions/ext_scanners.c cmark/extensions/strikethrough.c cmark/extensions/table.c
    cmark/extensions/tagfilter.c cmark/extensions/tasklist.c cmark/libcmark.h
    cmark/cmark-gfm_export.h cmark/cmark-gfm_version.h cmark/src/buffer.h cmark/src/chunk.h
    cmark/src/cmark-gfm.h cmark/src/cmark-gfm-extension_api.h cmark/src/cmark_ctype.h
    cmark/src/footnotes.h cmark/src/houdini.h cmark/src/html.h cmark/src/inlines.h
    cmark/src/iterator.h cmark/src/map.h cmark/src/node.h cmark/src/parser.h cmark/src/plugin.h
    cmark/src/references.h cmark/src/registry.h cmark/src/render.h cmark/src/scanners.h
    cmark/src/syntax_extension.h cmark/src/utf8.h cmark/extensions/autolink.h
    cmark/extensions/cmark-gfm-core-extensions.h cmark/extensions/ext_scanners.h
    cmark/extensions/strikethrough.h cmark/extensions/table.h cmark/extensions/tagfilter.h
    cmark/extensions/tasklist.h
)
target_compile_definitions(cmark PRIVATE
    QT_DEPRECATED_WARNINGS CMARK_GFM_STATIC_DEFINE CMARK_GFM_EXTENSIONS_STATIC_DEFINE)
target_include_directories(cmark PRIVATE cmark cmark/src cmark/extensions)

liteide_library(libvterm STATIC
    libvterm/include/vterm.h libvterm/include/vterm_keycodes.h libvterm/src/rect.h
    libvterm/src/utf8.h libvterm/src/vterm_internal.h libvterm/src/encoding.c
    libvterm/src/keyboard.c libvterm/src/mouse.c libvterm/src/parser.c libvterm/src/pen.c
    libvterm/src/screen.c libvterm/src/state.c libvterm/src/unicode.c libvterm/src/vterm.c
)

liteide_library(ptyqt STATIC
    ptyqt/core/iptyprocess.h ptyqt/core/ptyqt.h ptyqt/core/ptyqt.cpp
)
if(WIN32)
    target_sources(ptyqt PRIVATE ptyqt/core/conptyprocess.cpp ptyqt/core/conptyprocess.h)
else()
    target_sources(ptyqt PRIVATE ptyqt/core/unixptyprocess.cpp ptyqt/core/unixptyprocess.h)
endif()

target_include_directories(libucd PRIVATE libucd/include)
target_include_directories(libvterm PUBLIC libvterm/include)
