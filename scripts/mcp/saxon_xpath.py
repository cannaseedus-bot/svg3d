"""One inline XPath request per process. No user-supplied file names or URLs."""
import json
import re
import sys

from saxonche import PySaxonProcessor

FUNCTIONS = frozenset("""
abs avg boolean ceiling concat contains count data distinct-values empty ends-with
exists false floor head last local-name lower-case max min name namespace-uri
node normalize-space not number position reverse round starts-with string
string-join string-length subsequence substring substring-after substring-before
sum tail text true upper-case xs:decimal xs:double xs:integer xs:string
""".split())
STRING = re.compile(r"""(?:'(?:[^']|'')*'|"(?:[^"]|"")*")""")
NAME = re.compile(r"[A-Za-z_][A-Za-z0-9_.-]*")


def check_expression(expression):
    if not isinstance(expression, str) or not expression.strip() or len(expression) > 4096:
        raise ValueError("Expected a nonempty XPath expression up to 4096 characters")
    code = STRING.sub(" 0 ", expression)
    if (not code.isascii() or any(c in code for c in "'\"#{}$?\\") or "(:" in code
            or re.search(r"\bto\b", code) or code.count("(") > 64):
        raise ValueError("Unsupported syntax in the inline XPath profile")
    for function in re.findall(r"([\w.:-]+)\s*\(", code):
        if function not in FUNCTIONS:
            raise ValueError("Function outside the inline XPath profile")


def evaluate(request):
    expression = request["expression"]
    check_expression(expression)
    context = request.get("xml")
    namespaces = request.get("namespaces") or {}
    if context is not None and (not isinstance(context, str) or len(context.encode()) > 262144
                                or "<!DOCTYPE" in context or "<!ENTITY" in context):
        raise ValueError("Expected inline XML up to 256 KiB without DTD or entity declarations")
    if not isinstance(namespaces, dict) or len(namespaces) > 32:
        raise ValueError("Expected at most 32 namespace bindings")
    with PySaxonProcessor(license=False) as processor:
        for feature, setting in (("allowedProtocols", ""), ("allow-external-functions", "false")):
            processor.set_configuration_property("http://saxon.sf.net/feature/" + feature, setting)
        xpath = processor.new_xpath_processor()
        xpath.set_language_version("3.1")
        for prefix, uri in namespaces.items():
            if (not NAME.fullmatch(prefix) or prefix in {"fn", "xs", "xml", "xmlns"}
                    or not isinstance(uri, str) or not 0 < len(uri) <= 1024):
                raise ValueError("Invalid or reserved namespace binding")
            xpath.declare_namespace(prefix, uri)
        if context is not None:
            xpath.set_context(xdm_item=processor.parse_xml(xml_text=context))
        result = xpath.evaluate(expression)
        items = []
        remaining = 262144
        if result is not None:
            if result.size > 512:
                raise ValueError("XPath result exceeds 512 items")
            for item in result:
                if item.is_atomic:
                    row = dict(kind="atomic", type=item.primitive_type_name, value=item.string_value)
                elif item.is_node:
                    row = dict(kind="node", value=item.to_string())
                else:
                    raise ValueError("Only node and atomic results are supported")
                remaining -= len(json.dumps(row))
                if remaining < 0:
                    raise ValueError("XPath result exceeds 256 KiB")
                items.append(row)
        return dict(ok=True, engine=processor.version, xpath_version="3.1",
                    authority="evaluation_only", admission="not_evaluated", items=items)


if __name__ == "__main__":
    try:
        print(json.dumps(evaluate(json.load(sys.stdin)), separators=(",", ":")))
    except Exception as exc:
        print(json.dumps(dict(ok=False, error=str(exc)[:512])))
        sys.exit(1)
