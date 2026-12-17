/* Linux: what the core and the plugins show to who loads them (build_plugins.ps1: the linker's --version-script). All the rest stays inside:
 * else the copies of the core in one program would share what C++ has "one of per program" (inline variables, statics of templates and inline
 * functions: the loader takes the first copy's), and a DAW's own function of the same name would take the place of ours. */
{
    global: studio_core_api; clap_entry; GetPluginFactory; ModuleEntry; ModuleExit;
    local: *;
};
