"""ProjectSande CLI for the Unreal 5.9 editor. Uses Epic's bundled MCP client."""
import json
import re
import sys
import tomllib
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "ProjectSande.uproject"
META_TOOLS = {"list_toolsets", "describe_toolsets", "describe_tools", "call_tool"}


def check_instance(info):
    instance = info.get("_meta", {}).get("com.epicgames.unrealengine/instance", {})
    path = instance.get("projectFile")
    version = instance.get("engineVersion", "")
    if not path or Path(path).resolve() != PROJECT or not version.startswith("5.9."):
        raise ValueError(f"Expected {PROJECT} (UE 5.9), got {path} ({version}). Check the editor port.")
    return instance


def invoke(client, tool, arguments):
    result = client.call(tool, arguments)
    text = "\n".join(c["text"] for c in result.get("content", []) if c["type"] == "text")
    if result.get("isError"):
        raise ValueError(text or f"{tool} failed")
    return result.get("structuredContent", text or result)


def main(client, action, name):
    instance = check_instance(client.initialize())
    if action == "mcp" and name:
        args = json.load(sys.stdin)
        if name not in META_TOOLS or not isinstance(args, dict):
            raise ValueError("Expected a meta-tool name and a JSON object.")
        client.timeout = 180
        data = invoke(client, name, args)
        print(data if isinstance(data, str) else json.dumps(data, ensure_ascii=False, indent=2))
        return

    if action == "mcp":
        advertised = {entry["name"] for entry in client.tools()}
        if missing := META_TOOLS - advertised:
            raise ValueError(f"Missing {sorted(missing)}. Check Enable Tool Search in the editor.")
        print(f"{instance['projectFile']} | UE {instance['engineVersion']} | PID {instance['processId']}")
        print(f"{client.url} | MCP {client.negotiated} | {', '.join(sorted(advertised))}")
    if action in ("mcp", "tools"):
        listing = invoke(client, "list_toolsets", {})
        # Descriptions can include nested bullets. Only qualified names identify toolsets.
        toolsets = sorted(set(re.findall(r"^- (\w+(?:\.\w+)+):", listing, re.MULTILINE)))
        if not toolsets:
            raise ValueError("No toolsets found. Check the All Toolsets plugin.")
        if action == "tools":
            for toolset in toolsets:
                if name.casefold() in toolset.casefold():
                    print(toolset)
            return
        print(f"{len(toolsets)} toolsets")

    skills = invoke(client, "call_tool", {
        "toolset_name": "ToolsetRegistry.AgentSkillToolset", "tool_name": "ListSkills", "arguments": {}
    })["returnValue"]
    print(f"{len(skills)} UE skills")
    for key in sorted(skills):
        if (action == "mcp" and key.startswith("/Skills/Engine/") and key.count("/") == 3) or (
                action == "skills" and name.casefold() in key.casefold()):
            print(key)


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


if __name__ == "__main__":
    sys.path.insert(0, sys.argv[1])
    from mcp_smoke import Client, McpError

    try:
        with (ROOT / ".codex/config.toml").open("rb") as stream:
            url = tomllib.load(stream)["mcp_servers"]["unreal-mcp"]["url"]
        if not re.fullmatch(r"http://127\.0\.0\.1:[0-9]{1,5}/mcp", url):
            raise ValueError("Expected http://127.0.0.1:<port>/mcp in .codex/config.toml")
        # Keep loopback requests local and refuse redirects.
        urllib.request.install_opener(urllib.request.build_opener(
            urllib.request.ProxyHandler({}), NoRedirect()
        ))
        client = Client(url, timeout=12)
        try:
            main(client, sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "")
        finally:
            client.close()
    except (OSError, ValueError, KeyError, TypeError, McpError) as error:
        sys.exit(f"Unreal MCP: {error}")
