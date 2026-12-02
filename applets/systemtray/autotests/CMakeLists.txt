ecm_add_tests(systemtraymodeltest.cpp sortedsystemtraymodeltest.cpp systemtrayconfigmodeltest.cpp
    LINK_LIBRARIES systemtray_static
    Qt::Test
)

target_sources(systemtrayconfigmodeltest PRIVATE ../systemtrayconfigmodel.cpp)
