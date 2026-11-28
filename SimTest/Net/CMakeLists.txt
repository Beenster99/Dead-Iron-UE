# Opening the router's port (UPnP): the search, the router's description and the SOAP messages.
di_sim_test(upnp_test upnp_test.cpp)
target_include_directories(upnp_test PRIVATE ${DI_SOURCE}/Net)
