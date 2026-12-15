"""Read and validate the shared model registry (Python 3.11+)."""
import json
import pathlib
import sys
import tomllib

def read_registry(path):
    registry = tomllib.loads(pathlib.Path(path).read_text(encoding="utf-8-sig"))
    launcher = registry["providers"]["llama_cpp"]
    for field in ("binary", "host", "grammar_directory"):
        if not isinstance(launcher.get(field), str) or not launcher[field]:
            raise ValueError(f"llama_cpp.{field} must be a nonempty string")
    for field in ("port", "coder_port"):
        if type(launcher.get(field)) is not int or not 1 <= launcher[field] <= 65535:
            raise ValueError(f"llama_cpp.{field} must be a valid port")
    for field in ("mlock", "continuous_batching"):
        if type(launcher.get(field)) is not bool:
            raise ValueError(f"llama_cpp.{field} must be boolean")
    gguf = {}
    for key, model in registry["models"].items():
        provider, mode = model.get("provider"), model.get("mode")
        expected = {"ollama": {"ollama", "remote_disabled"}, "llama_cpp": {"gguf"}}
        if provider not in expected or mode not in expected[provider]:
            raise ValueError(f"{key}: invalid provider/mode combination")
        if not isinstance(model.get("model"), str) or not model["model"]:
            raise ValueError(f"{key}: model is required")
        if mode == "remote_disabled" and (model.get("local_inference") is not False or model.get("remote_dispatch") is not False):
            raise ValueError(f"{key}: remote_disabled requires inference and dispatch disabled")
        if mode == "gguf":
            if not isinstance(model.get("gguf"), str) or not model["gguf"]:
                raise ValueError(f"{key}: gguf path is required")
            if type(model.get("context_size")) is not int or model["context_size"] <= 0:
                raise ValueError(f"{key}: context_size must be positive")
            ident = model.get("launch_id", model["model"])
            if ident in gguf:
                raise ValueError(f"Duplicate launch_id: {ident}")
            gguf[ident] = dict(model, path=model["gguf"], ctx=model["context_size"],
                               family=model.get("family", ""), note=model.get("note", ""))
    registry["launcher"] = dict(models=gguf, binary=launcher["binary"],
                                binary_exists=pathlib.Path(launcher["binary"]).is_file(),
                                settings=launcher)
    return registry


if __name__ == "__main__":
    result = read_registry(sys.argv[1])
    print(json.dumps(result["launcher"] if "--launcher" in sys.argv[2:] else result))
