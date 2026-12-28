# Resolve the exact runtime list used by the SDK builder and installer.
defineReplace(qvCodecRuntime) {
    name = $$1
    root = $$2
    required = $$3
    dlls = $$4
    isEmpty(dlls): error("Missing runtime list for lib$${name}.")
    paths =
    for(dll, dlls) {
        required += bin/$$dll
        paths += $$root/bin/$$dll
    }
    for(file, required) {
        isEmpty(root)|!exists($$root/$$file) {
            variable = $$upper($$name)
            error("Incomplete lib$${name} SDK (missing $$file). Run scripts/install-lib$${name}.ps1 for MSVC x64, set $${variable}_ROOT or use CONFIG+=qv_without_$${name}.")
        }
    }
    return($$paths)
}
