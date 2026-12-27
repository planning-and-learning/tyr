add_executable(astar_eager "astar_eager.cpp")
target_link_libraries(astar_eager tyr::core)

add_executable(gbfs_lazy "gbfs_lazy.cpp")
target_link_libraries(gbfs_lazy tyr::core)

add_executable(iw "iw.cpp")
target_link_libraries(iw tyr::core)

add_executable(siw "siw.cpp")
target_link_libraries(siw tyr::core)
