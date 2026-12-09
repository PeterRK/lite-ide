liteide_library(liteapi STATIC
    liteapi/liteobj.h liteapi/liteapi.h liteapi/litehtml.h liteapi/liteqt.h liteapi/liteutil.h
    liteapi/liteids.h
)
target_compile_definitions(liteapi PRIVATE LITEAPI_LIBRARY)

liteide_library(liteenvapi STATIC
    liteenvapi/liteenvapi.h liteenvapi/gotoolchainquery.h liteenvapi/gotoolchainquery.cpp
    liteenvapi/gotoolinstaller.h liteenvapi/gotoolinstaller.cpp
)
target_link_libraries(liteenvapi PRIVATE liteapi)

liteide_library(litefindapi STATIC
    litefindapi/litefindapi.h
)
target_link_libraries(litefindapi PRIVATE liteapi)

liteide_library(litebuildapi STATIC
    litebuildapi/litebuildapi.h
)
target_link_libraries(litebuildapi PRIVATE liteapi)

liteide_library(liteeditorapi STATIC
    liteeditorapi/liteeditorapi.h
)
target_link_libraries(liteeditorapi PRIVATE liteapi)

liteide_library(litedebugapi STATIC
    litedebugapi/litedebugapi.h
)
target_link_libraries(litedebugapi PRIVATE liteapi)

liteide_library(litettyapi STATIC
    litettyapi/litettyapi.h
)
target_link_libraries(litettyapi PRIVATE liteapi)

liteide_library(docbrowserapi STATIC
    docbrowserapi/docbrowserapi.h
)
target_compile_definitions(docbrowserapi PRIVATE DOCBROWSERAPI_LIBRARY)
target_link_libraries(docbrowserapi PRIVATE liteapi)
target_include_directories(docbrowserapi PUBLIC docbrowserapi)

liteide_library(golangdocapi STATIC
    golangdocapi/golangdocapi.h
)
target_compile_definitions(golangdocapi PRIVATE DOCBROWSERAPI_LIBRARY)
target_link_libraries(golangdocapi PRIVATE liteapi)

liteide_library(quickopenapi STATIC
    quickopenapi/quickopenapi.h
)
target_link_libraries(quickopenapi PRIVATE liteapi)

liteide_library(terminalapi STATIC
    terminalapi/terminalapi.h
)
target_link_libraries(terminalapi PRIVATE liteapi)
