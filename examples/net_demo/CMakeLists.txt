add_executable(net_demo
    main.cpp
    demo_component.cpp
)

target_include_directories(net_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(net_demo PRIVATE ftxone)
target_compile_features(net_demo PRIVATE cxx_std_17)

if(WIN32)
    target_link_libraries(net_demo PRIVATE ws2_32)
endif()

if(MSVC)
    target_compile_options(net_demo PRIVATE /utf-8 /W3)
endif()
