Import("env")

# Enable strict -Wall -Wextra warnings strictly for our variant sources without
# breaking third-party libraries that rely on upstream MeshCore's global -w flag.
def apply_strict_variant_flags(env, node):
    src_path = node.get_path().replace("\\", "/")
    if "variants/radiomaster_bandit_nano_v1_4/" in src_path:
        return env.Object(
            node,
            CCFLAGS=[f for f in env["CCFLAGS"] if f != "-w"] + ["-Wall", "-Wextra"],
            CXXFLAGS=[f for f in env["CXXFLAGS"] if f != "-w"] + ["-Wall", "-Wextra"],
        )
    return node

env.AddBuildMiddleware(apply_strict_variant_flags)
