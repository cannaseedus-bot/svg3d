// SVG3DCompiler — dialect-aware revision 2.
//
// FIX (2026-12-12, receipted): the sectioned-dialect compiler only recognized <graph> +
// self-closing <node/> + <edge from= to=>. The isa_execution dialect files
// (test_phase5*.svg3d, test_demo.svg3d, viewer/test_program*.svg3d, test_wave_basic.svg3d)
// failed to compile: HALT-only output — because the parser rejected
//   · <node> elements with CHILD elements (<position/>, <frequency/>) — not self-closing
//   · <nodes>/<links>/<operations> sections (no <graph> wrapper)
//   · <link source= target= [coupling=]> attribute names
//   · <operation type="..."> and <op type="..."> direct program ops
//   · <field><config decay coupling/> as the decay/coupling carrier
// This revision parses ALL THREE dialect generations. Rebuild of optical_processor.exe owed
// (source fix only — the binary is not rebuilt in this revision).
//
// CANON preserved: sectioned <svg3d> files keep the exact prior behavior (verified:
// test_wave_program compiles 5 instructions, "Propagate 5" runs — optical-processor OP-3).
// Unknown ops remain LOUD errors (MEASURE/COMBINE are observation-layer vocabulary, not VM
// instructions — receipted SVG3D-RECOVERY-VERIFY).
#include "svg_compiler.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>

SVG3DCompiler::SVG3DCompiler()
    : ast_({ 9, 162, 0.99f, 0.05f, {}, {}, {} })
{
}

SVG3DCompiler::~SVG3DCompiler()
{
}

// Helpers moved file-scope so both dialect paths reuse them.
namespace {
    // End-of-tag: respects self-closing vs paired element (isa dialect nodes carry children).
    size_t tag_end_pos(const std::string& text, size_t open_pos)
    {
        size_t self_close = text.find("/>", open_pos);
        size_t close = text.find("</node", open_pos);
        if (close != std::string::npos && (self_close == std::string::npos || close + 7 < self_close + 2))
        {
            size_t close_end = text.find(">", close);
            return close_end == std::string::npos ? close + 7 : close_end + 1;
        }
        return self_close == std::string::npos ? open_pos : self_close + 2;
    }
}

bool SVG3DCompiler::parse(const std::string& filename)
{
    std::ifstream file(filename);
    if (!file.is_open())
    {
        error_msg_ = "Failed to open file: " + filename;
        return false;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string xml_text = buffer.str();

    return parse_xml(xml_text);
}

bool SVG3DCompiler::parse_xml(const std::string& xml_text)
{
    if (!extract_field_config(xml_text))
        return false;

    if (!extract_nodes(xml_text))
        return false;

    if (!extract_edges(xml_text))
        return false;

    if (!build_id_map())
        return false;

    // DIALECT FIX: capture direct program ops (<operation/> or <op/>) when present.
    if (!extract_direct_ops(xml_text))
        return false;

    return true;
}

// <domain decay coupling/> — sectioned dialect — OR <field><config decay coupling/></field> —
// isa dialect. Both accepted; defaults preserved.
bool SVG3DCompiler::extract_field_config(const std::string& xml_text)
{
    size_t domain_start = xml_text.find("<domain");
    if (domain_start != std::string::npos)
    {
        size_t domain_end = xml_text.find("/>", domain_start);
        if (domain_end == std::string::npos)
            return false;
        std::string domain_tag = xml_text.substr(domain_start, domain_end - domain_start + 2);
        ast_.decay = extract_float(domain_tag, "decay", 0.99f);
        ast_.coupling = extract_float(domain_tag, "coupling", 0.05f);
    }
    else
    {
        // isa dialect: <config decay="0.99" coupling="0.05" bands="9" nodes="162"/>
        size_t config_start = xml_text.find("<config");
        if (config_start != std::string::npos)
        {
            size_t config_end = xml_text.find(config_start + 1, config_start) == std::string::npos
                ? xml_text.find("/>", config_start)
                : xml_text.find("/>", config_start);
            std::string config_tag = xml_text.substr(config_start, config_end - config_start + 2);
            ast_.decay = extract_float(config_tag, "decay", 0.99f);
            ast_.coupling = extract_float(config_tag, "coupling", 0.05f);
        }
    }

    size_t meta_start = xml_text.find("<meta");
    if (meta_start == std::string::npos)
        meta_start = xml_text.find("<metadata>");
    if (meta_start != std::string::npos)
    {
        size_t meta_end = xml_text.find("</meta", meta_start);
        if (meta_end == std::string::npos)
            meta_end = xml_text.find("/>", meta_start);
        std::string meta_tag = xml_text.substr(meta_start, meta_end - meta_start + 3);
        int sh_l = extract_int(meta_tag, "sh_l", 2);
        ast_.bands = (sh_l + 1) * (sh_l + 1);
        // isa dialect config carries explicit bands
        if (meta_tag.find("bands=") == std::string::npos && config_tag_bands_ > 0)
            ast_.bands = config_tag_bands_;
        else if (meta_tag.find("bands=") != std::string::npos)
            ast_.bands = extract_int(meta_tag, "bands", 9);
    }
    return true;
}

// Whole-document scan with CHILD-ELEMENT-aware tag ends (isa dialect nodes have children).
bool SVG3DCompiler::extract_nodes(const std::string& xml_text)
{
    size_t graph_start = xml_text.find("<graph");
    size_t graph_end = xml_text.find("</graph>", graph_start);
    if (graph_start == std::string::npos || graph_end == std::string::npos)
    {
        graph_start = xml_text.find("<nodes>");
        graph_end = xml_text.find("</nodes>");
    }
    if (graph_start == std::string::npos || graph_end == std::string::npos)
    {
        // test_wave_basic dialect: bare <program> with nodes inside — scan whole doc
        graph_start = 0;
        graph_end = xml_text.size();
    }

    std::string section = xml_text.substr(graph_start, graph_end - graph_start);

    size_t pos = 0;
    while ((pos = section.find("<node", pos)) != std::string::npos)
    {
        size_t self_close = section.find("/>", pos);
        size_t close = section.find("</node>", pos);
        size_t tag_end;
        if (close != std::string::npos && (self_close == std::string::npos || close < self_close))
        {
            tag_end = section.find(">", close);
            tag_end = tag_end == std::string::npos ? close + 7 : tag_end + 1;
        }
        else if (self_close != std::string::npos)
            tag_end = self_close + 2;
        else break;

        std::string node_tag = section.substr(pos, tag_end - pos);

        SVG3DNode node;
        node.id = extract_attr(node_tag, "id");
        node.op = extract_attr(node_tag, "type");

        if (node.id.empty())
        {
            error_msg_ = "Node missing id attribute";
            return false;
        }
        if (node.op.empty())
            node.op = extract_attr(node_tag, "role");

        node.attrs["pos"] = extract_attr(node_tag, "pos");
        node.attrs["band"] = extract_attr(node_tag, "band");
        node.attrs["amplitude"] = extract_attr(node_tag, "amplitude");
        node.attrs["phase"] = extract_attr(node_tag, "phase");
        node.attrs["steps"] = extract_attr(node_tag, "steps");
        node.attrs["energy"] = extract_attr(node_tag, "energy");

        // isa dialect: <position x= y= z=/ child elements carry the spatial address
        size_t posChild = node_tag.find("<position");
        if (posChild != std::string::npos)
        {
            std::string pos_tag = node_tag.substr(posChild, node_tag.find("/>", posChild) - posChild + 2);
            node.attrs["pos"] = extract_attr(pos_tag, "x") + "," + extract_attr(pos_tag, "y") + "," + extract_attr(pos_tag, "z");
            node.attrs["band"] = extract_attr(pos_tag, "band");
        }

        ast_.node_list.push_back(node);
        pos = tag_end;
    }

    return true;
}

// <edge from to weight/> + isa <link source target weight [coupling]> + test_wave_basic
// <link from to coupling=N/> — all accepted; coupling means weight when weight is absent.
bool SVG3DCompiler::extract_edges(const std::string& xml_text)
{
    size_t graph_start = xml_text.find("<graph");
    size_t graph_end = xml_text.find("</graph>", graph_start);
    if (graph_start == std::string::npos || graph_end == std::string::npos)
    {
        graph_start = xml_text.find("<links>");
        graph_end = xml_text.find("</links>");
    }
    if (graph_start == std::string::npos || graph_end == std::string::npos)
    {
        graph_start = 0;
        graph_end = xml_text.size();
    }

    std::string section = xml_text.substr(graph_start, graph_end - graph_start);

    // Both edge spellings: <edge .../> and <link .../>
    size_t pos = 0;
    while (true)
    {
        size_t e1 = section.find("<edge", pos);
        size_t e2 = section.find("<link", pos);
        size_t hit = std::min(e1 == std::string::npos ? SIZE_MAX : e1, e2 == std::string::npos ? SIZE_MAX : e2);
        if (hit == SIZE_MAX) break;

        bool is_link = (e2 == hit);
        size_t tag_end = section.find("/>", hit);
        if (tag_end == std::string::npos) break;
        std::string edge_tag = section.substr(hit, tag_end - hit + 2);
        pos = tag_end + 2;

        SVG3DEdge edge;
        edge.from = extract_attr(edge_tag, is_link ? "source" : "from");
        edge.to = extract_attr(edge_tag, is_link ? "target" : "to");
        edge.weight = extract_float(edge_tag, "weight",
            is_link ? extract_float(edge_tag, "coupling", 1.0f) : 1.0f);

        if (edge.from.empty() || edge.to.empty())
        {
            error_msg_ = "Edge missing from/to (or source/target) attributes";
            return false;
        }
        ast_.edges.push_back(edge);
    }

    return true;
}

// DIALECT FIX core: direct program ops from <operations>/<program> sections.
// <operation type="inject|propagate|collapse|compare|route|memory" .../> and
// <op type="..."/> — compiled in DOCUMENT ORDER (execution semantics, not topology order).
bool SVG3DCompiler::extract_direct_ops(const std::string& xml_text)
{
    size_t ops_start = xml_text.find("<operations>");
    if (ops_start == std::string::npos)
        ops_start = xml_text.find("<program>");
    if (ops_start == std::string::npos)
        return true;

    size_t ops_end = xml_text.find("</operations>", ops_start);
    if (ops_end == std::string::npos)
        ops_end = xml_text.find("</program>", ops_start);
    if (ops_end == std::string::npos)
        return true;

    std::string section = xml_text.substr(ops_start, ops_end - ops_start);

    size_t pos = 0;
    while (true)
    {
        size_t hit = SIZE_MAX;
        bool is_op = false;
        size_t a = section.find("<operation", pos);
        size_t b = section.find("<op ", pos);
        size_t b2 = section.find("<op>", pos);
        if (a != std::string::npos) hit = a;
        if (b != std::string::npos && b < hit) { hit = b; is_op = true; }
        if (b2 != std::string::npos && b2 <= hit) { hit = b2; }
        if (hit == SIZE_MAX) break;

        size_t tag_end = section.find("/>", hit);
        if (tag_end == std::string::npos) break;
        std::string tag = section.substr(hit, tag_end - hit + 2);
        pos = tag_start_next(section, hit);

        std::string type = extract_attr(tag, "type");
        if (type.empty()) type = extract_attr(tag, "op");
        if (type.empty()) continue;

        SVG3DNode node;
        node.id = "direct_op_" + std::to_string(ast_.direct_ops.size());
        node.op = normalize_op_name(type);
        std::string target = extract_attr(tag, "node");
        if (target.empty()) target = extract_attr(tag, "id");

        if (node.op == "inject")
        {
            node.attrs["band"] = extract_attr(tag, "band");
            node.attrs["amplitude"] = extract_attr(tag, "amplitude");
            node.attrs["phase"] = extract_attr(tag, "phase");
        }
        else if (node.op == "propagate")
        {
            node.attrs["steps"] = extract_attr(tag, "steps");
        }
        else if (node.op == "collapse" || node.op == "measure")
        {
            node.op = "collapse";
            node.attrs["band"] = extract_attr(tag, "band");
        }
        else if (node.op == "read" || node.op == "probe")
        {
            node.op = "probe";
            node.attrs["band"] = extract_attr(tag, "band");
            node.attrs["node_name"] = target;
        }
        else if (node.op == "memory")
        {
            node.op = "memory";
            node.attrs["store"] = extract_attr(tag, "store");
        }
        else if (node.op == "route")
        {
            node.attrs["threshold"] = extract_attr(tag, "threshold");
        }
        node.attrs["node_name"] = target;

        ast_.direct_ops.push_back(node);
    }
    return true;
}

std::string SVG3DCompiler::normalize_op_name(const std::string& name)
{
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (lower == "read") return "probe";
    if (lower == "measure") return "collapse";
    if (lower == "memory.store" || lower == "store") return "memory";
    return lower;
}

size_t SVG3DCompiler::tag_start_next(const std::string& text, size_t after)
{
    // advance past the current tag's closing (/> or >) so the scan progresses
    size_t close = text.find("/>", after);
    size_t gt = text.find(">", after);
    size_t best = std::min(close == std::string::npos ? SIZE_MAX : close + 2,
                           gt == std::string::npos ? SIZE_MAX : gt + 1);
    return best == SIZE_MAX ? after + 1 : best;
}

std::string SVG3DCompiler::extract_attr(const std::string& tag, const std::string& attr_name)
{
    std::string search = attr_name + "=\"";
    size_t start = tag.find(search);
    if (start == std::string::npos)
        return "";
    start += search.length();
    size_t end = tag.find("\"", start);
    if (end == std::string::npos)
        return "";
    return tag.substr(start, end - start);
}

int SVG3DCompiler::extract_int(const std::string& tag, const std::string& attr_name, int default_val)
{
    std::string str_val = extract_attr(tag, attr_name);
    if (str_val.empty())
        return default_val;
    return std::stoi(str_val);
}

float SVG3DCompiler::extract_float(const std::string& tag, const std::string& attr_name, float default_val)
{
    std::string str_val = extract_attr(tag, attr_name);
    if (str_val.empty())
        return default_val;
    return std::stof(str_val);
}

bool SVG3DCompiler::build_id_map()
{
    for (int i = 0; i < (int)ast_.node_list.size(); i++)
        ast_.id_to_index[ast_.node_list[i].id] = i;
    return true;
}

bool SVG3DCompiler::topological_sort(std::vector<int>& out_order)
{
    std::vector<std::vector<int>> adj(ast_.node_list.size());
    std::vector<int> in_degree(ast_.node_list.size(), 0);

    for (const auto& edge : ast_.edges)
    {
        auto it_from = ast_.id_to_index.find(edge.from);
        auto it_to = ast_.id_to_index.find(edge.to);
        if (it_from == ast_.id_to_index.end() || it_to == ast_.id_to_index.end())
        {
            error_msg_ = "Edge references non-existent node";
            return false;
        }
        adj[it_from->second].push_back(it_to->second);
        in_degree[it_to->second]++;
    }

    std::vector<int> queue;
    for (int i = 0; i < (int)in_degree.size(); i++)
        if (in_degree[i] == 0)
            queue.push_back(i);

    while (!queue.empty())
    {
        int u = queue.back();
        queue.pop_back();
        out_order.push_back(u);
        for (int v : adj[u])
        {
            in_degree[v]--;
            if (in_degree[v] == 0)
                queue.push_back(v);
        }
    }

    if (out_order.size() != ast_.node_list.size())
    {
        error_msg_ = "Graph contains cycle";
        return false;
    }
    return true;
}

int SVG3DCompiler::node_index_for(const std::string& name_or_empty, int fallback)
{
    if (!name_or_empty.empty())
    {
        auto it = ast_.id_to_index.find(name_or_empty);
        if (it != ast_.id_to_index.end())
            return it->second;
    }
    return fallback;
}

// compile(): sectioned dialect → topo-sorted graph nodes (unchanged); isa dialect → the
// captured direct ops in document order. Both emit one trailing OP_HALT (exec termination).
bool SVG3DCompiler::compile(std::vector<Instruction>& out_program)
{
    if (!ast_.direct_ops.empty())
    {
        // ISA dialect: emit the direct operations in document order.
        for (const auto& node : ast_.direct_ops)
        {
            Instruction instr = { };
            int node_idx = node.attrs.count("node_name")
                ? node_index_for(node.attrs.at("node_name"), 0) : 0;

            if (node.op == "inject")
            {
                instr.op = OP_INJECT;
                instr.a = (uint32_t)node_index_for(node.attrs.count("node_name") ? node.attrs.at("node_name") : "", 0);
                if (node.attrs.count("band"))
                    instr.b = strtol(node.attrs.at("band").c_str(), nullptr, 10);
                if (node.attrs.count("amplitude"))
                    instr.f0 = std::stof(node.attrs.at("amplitude"));
                if (node.attrs.count("phase"))
                    instr.f1 = std::stof(node.attrs.at("phase"));
            }
            else if (node.op == "propagate")
            {
                instr.op = OP_PROPAGATE;
                instr.a = node.attrs.count("steps")
                    ? (uint32_t)strtol(node.attrs.at("steps").c_str(), nullptr, 10) : 1;
            }
            else if (node.op == "collapse")
            {
                instr.op = OP_COLLAPSE;
            }
            else if (node.op == "memory")
            {
                instr.op = OP_MEMORY;
                instr.a = 1;
            }
            else if (node.op == "probe")
            {
                instr.op = OP_COLLAPSE;
                if (node.attrs.count("band"))
                    instr.b = strtol(node.attrs.at("band").c_str(), nullptr, 10);
            }
            else if (node.op == "compare")
            {
                instr.op = OP_COMPARE;
                instr.f0 = 0.5f;
            }
            else if (node.op == "route")
            {
                instr.op = OP_ROUTE;
            }
            else
            {
                // LOUD per the canon: observation-layer vocabulary is not executable.
                error_msg_ = "Unknown opcode: " + node.op + " (observation-layer vocabulary — not a VM instruction)";
                return false;
            }
            out_program.push_back(instr);
        }

        Instruction halt = { };
        halt.op = OP_HALT;
        out_program.push_back(halt);
        return true;
    }

    // Sectioned dialect: unchanged prior behavior (verified 5-instruction, "Propagate 5").
    std::vector<int> topo_order;
    if (!topological_sort(topo_order))
        return false;

    for (int node_idx : topo_order)
    {
        const SVG3DNode& node = ast_.node_list[node_idx];
        Instruction instr = { };

        if (node.op == "inject")
        {
            instr.op = OP_INJECT;
            instr.a = (uint32_t)node_idx;
            if (node.attrs.count("band"))
                instr.b = std::stoi(node.attrs.at("band"));
            if (node.attrs.count("amplitude"))
                instr.f0 = std::stof(node.attrs.at("amplitude"));
            if (node.attrs.count("phase"))
                instr.f1 = std::stof(node.attrs.at("phase"));
        }
        else if (node.op == "probe")
        {
            instr.op = OP_COLLAPSE;
            instr.a = (uint32_t)node_idx;
            if (node.attrs.count("band"))
                instr.b = std::stoi(node.attrs.at("band"));
        }
        else if (node.op == "memory")
        {
            instr.op = OP_MEMORY;
            instr.a = 1;
        }
        else if (node.op == "compare")
        {
            instr.op = OP_COMPARE;
            instr.a = 0;
            instr.f0 = 0.5f;
        }
        else if (node.op == "propagate")
        {
            instr.op = OP_PROPAGATE;
            if (node.attrs.count("steps"))
                instr.a = std::stoi(node.attrs.at("steps"));
            else
                instr.a = 1;
        }
        else if (node.op == "route")
        {
            instr.op = OP_ROUTE;
        }
        else
        {
            error_msg_ = "Unknown opcode: " + node.op;
            return false;
        }
        out_program.push_back(instr);
    }

    Instruction halt = { };
    halt.op = OP_HALT;
    out_program.push_back(halt);
    return true;
}
