#include "forge/registry.hpp"

#include "forge/fsutil.hpp"

namespace forge {
namespace {

LanguageSupport full(bool rule, const std::string& notes = "") {
    LanguageSupport s;
    s.rule_transform = rule;
    s.notes = notes;
    return s;
}

LanguageSupport detect_only(const std::string& notes) {
    LanguageSupport s;
    s.plan = false;
    s.rule_transform = false;
    s.llm_transform = false;
    s.notes = notes;
    return s;
}

LanguageSpec L(std::string id, std::string name, std::vector<std::string> cats,
               std::vector<std::string> exts, std::string grammar, std::string family,
               bool meaningful, LanguageSupport support,
               std::vector<std::string> filenames = {},
               std::vector<std::string> aliases = {},
               std::vector<std::string> hints = {}) {
    LanguageSpec spec;
    spec.id = std::move(id);
    spec.name = std::move(name);
    spec.categories = std::move(cats);
    spec.extensions = std::move(exts);
    spec.filenames = std::move(filenames);
    spec.tree_sitter = std::move(grammar);
    spec.family = std::move(family);
    spec.migration_meaningful = meaningful;
    spec.support = std::move(support);
    spec.aliases = std::move(aliases);
    spec.content_hints = std::move(hints);
    return spec;
}

const char* kHdl = "HDL/shader: detect and analyze only. Application migration is not meaningful.";
const char* kVis = "Visual/block language: detect and analyze only.";
const char* kEso = "Esoteric language: detect and analyze only. Migration is not meaningful.";
const char* kQ = "Query language: detect, analyze, and plan. Dialect rewrite is not fully automatic.";

}  // namespace

const std::vector<LanguageSpec>& all_languages() {
    static const std::vector<LanguageSpec> langs = {
        L("javascript", "JavaScript", {"web"}, {".js", ".mjs", ".cjs"}, "javascript", "c-like", true,
          full(true, "Rule-based JavaScript to TypeScript."), {"package.json"}),
        L("typescript", "TypeScript", {"web"}, {".ts", ".tsx"}, "", "c-like", true, full(false)),
        L("html", "HTML", {"web"}, {".html", ".htm"}, "html", "markup", true, full(false)),
        L("css", "CSS", {"web"}, {".css", ".scss"}, "", "markup", true, full(false)),
        L("php", "PHP", {"web", "enterprise"}, {".php"}, "php", "c-like", true,
          full(true, "Rule-based PHP 5/7 to 8 upgrades."), {"composer.json"}),
        L("python", "Python", {"web", "data-ai-ml", "enterprise", "scripting-devops"}, {".py"}, "python",
          "indent", true, full(true, "Rule-based Python 2 to 3."), {"requirements.txt", "pyproject.toml"}),
        L("java", "Java", {"web", "enterprise", "mobile", "jvm"}, {".java"}, "java", "c-like", true,
          full(true, "Java to Kotlin subset and Java EE flagship path."), {"pom.xml"}),
        L("ruby", "Ruby", {"web", "enterprise", "scripting-devops"}, {".rb"}, "", "script", true, full(false),
          {"Gemfile"}),
        L("go", "Go", {"web", "systems-embedded", "enterprise", "concurrent"}, {".go"}, "go", "c-like", true,
          full(false), {"go.mod"}),
        L("csharp", "C#", {"web", "enterprise", "mobile"}, {".cs"}, "", "c-like", true, full(false)),
        L("kotlin", "Kotlin", {"web", "enterprise", "mobile", "jvm"}, {".kt", ".kts"}, "", "c-like", true,
          full(false)),
        L("swift", "Swift", {"web", "mobile"}, {".swift"}, "", "c-like", true, full(false)),
        L("r", "R", {"data-ai-ml"}, {".r"}, "", "script", true, full(false)),
        L("sql", "SQL", {"data-ai-ml", "database-query"}, {".sql"}, "", "sql", true, full(false, kQ)),
        L("julia", "Julia", {"data-ai-ml"}, {".jl"}, "", "script", true, full(false)),
        L("scala", "Scala", {"data-ai-ml", "enterprise", "functional", "jvm", "concurrent"}, {".scala"}, "",
          "c-like", true, full(false)),
        L("matlab", "MATLAB", {"data-ai-ml"}, {".matlab"}, "", "script", true, full(false)),
        L("sas", "SAS", {"data-ai-ml"}, {".sas"}, "", "script", true, full(false)),
        L("wolfram", "Wolfram Language", {"data-ai-ml"}, {".wl", ".wls"}, "", "functional", true, full(false)),
        L("c", "C", {"systems-embedded"}, {".c"}, "c", "c-like", true, full(false)),
        L("cpp", "C++", {"systems-embedded", "concurrent"}, {".cpp", ".cc", ".cxx", ".hpp"}, "", "c-like", true,
          full(false), {}, {"c++"}),
        L("rust", "Rust", {"systems-embedded", "concurrent"}, {".rs"}, "rust", "c-like", true, full(false),
          {"Cargo.toml"}),
        L("assembly", "Assembly", {"systems-embedded"}, {".s", ".asm"}, "", "asm", true, full(false), {}, {"asm"}),
        L("d", "D", {"systems-embedded"}, {".d"}, "", "c-like", true, full(false)),
        L("zig", "Zig", {"systems-embedded"}, {".zig"}, "", "c-like", true, full(false)),
        L("nim", "Nim", {"systems-embedded"}, {".nim"}, "", "indent", true, full(false)),
        L("ada", "Ada", {"systems-embedded", "concurrent"}, {".adb", ".ads"}, "", "generic", true, full(false)),
        L("pascal", "Pascal", {"systems-embedded", "legacy"}, {".pas", ".pp"}, "", "generic", true, full(false)),
        L("fortran", "Fortran", {"systems-embedded", "legacy"}, {".f90", ".f", ".for"}, "", "generic", true,
          full(false)),
        L("cobol", "COBOL", {"systems-embedded", "legacy", "enterprise-legacy"}, {".cob", ".cbl"}, "", "cobol",
          true, full(false)),
        L("objc", "Objective-C", {"mobile"}, {".mm"}, "", "c-like", true, full(false), {}, {"objective-c"}),
        L("dart", "Dart", {"mobile"}, {".dart"}, "", "c-like", true, full(false), {"pubspec.yaml"}),
        L("vbnet", "VB.NET", {"enterprise"}, {".vb"}, "", "generic", true, full(false), {}, {"vb.net"}),
        L("bash", "Bash/Shell", {"scripting-devops"}, {".sh", ".bash"}, "", "script", true, full(false), {},
          {"shell"}),
        L("powershell", "PowerShell", {"scripting-devops"}, {".ps1"}, "", "script", true, full(false)),
        L("perl", "Perl", {"scripting-devops"}, {".pm", ".perl"}, "", "script", true, full(false)),
        L("awk", "AWK", {"scripting-devops"}, {".awk"}, "", "script", true, full(false)),
        L("sed", "Sed", {"scripting-devops"}, {".sed"}, "", "script", true, full(false)),
        L("tcl", "Tcl", {"scripting-devops"}, {".tcl"}, "", "script", true, full(false)),
        L("plsql", "PL/SQL", {"database-query"}, {".pls", ".pks", ".pkb"}, "", "sql", true, full(false, kQ)),
        L("tsql", "T-SQL", {"database-query"}, {".tsql"}, "", "sql", true, full(false, kQ)),
        L("mongodb", "MongoDB queries", {"database-query"}, {".mongodb.js"}, "", "script", true, full(false, kQ)),
        L("cypher", "Cypher", {"database-query"}, {".cypher", ".cyp"}, "", "sql", true, full(false, kQ)),
        L("sparql", "SPARQL", {"database-query"}, {".sparql", ".rq"}, "", "sql", true, full(false, kQ)),
        L("datalog", "Datalog", {"database-query"}, {".datalog", ".dl"}, "", "logic", true, full(false, kQ)),
        L("haskell", "Haskell", {"functional"}, {".hs"}, "", "functional", true, full(false)),
        L("ocaml", "OCaml", {"functional"}, {".ml", ".mli"}, "", "functional", true, full(false)),
        L("fsharp", "F#", {"functional"}, {".fs", ".fsx"}, "", "functional", true, full(false), {}, {"f#"}),
        L("elixir", "Elixir", {"functional", "concurrent"}, {".ex", ".exs"}, "", "functional", true, full(false)),
        L("erlang", "Erlang", {"functional", "concurrent"}, {".erl"}, "", "functional", true, full(false)),
        L("clojure", "Clojure", {"functional", "jvm", "concurrent"}, {".clj", ".cljs"}, "", "lisp", true,
          full(false)),
        L("lisp", "Lisp", {"functional", "legacy"}, {".lisp", ".lsp"}, "", "lisp", true, full(false)),
        L("scheme", "Scheme", {"functional"}, {".scm"}, "", "lisp", true, full(false)),
        L("racket", "Racket", {"functional"}, {".rkt"}, "", "lisp", true, full(false)),
        L("elm", "Elm", {"functional", "web"}, {".elm"}, "", "functional", true, full(false)),
        L("purescript", "PureScript", {"functional"}, {".purs"}, "", "functional", true, full(false)),
        L("groovy", "Groovy", {"jvm"}, {".groovy"}, "", "c-like", true, full(false)),
        L("ceylon", "Ceylon", {"jvm"}, {".ceylon"}, "", "c-like", true, full(false)),
        L("xtend", "Xtend", {"jvm"}, {".xtend"}, "", "c-like", true, full(false)),
        L("fantom", "Fantom", {"jvm"}, {".fan"}, "", "c-like", true, full(false)),
        L("solidity", "Solidity", {"blockchain"}, {".sol"}, "", "c-like", true, full(false)),
        L("vyper", "Vyper", {"blockchain"}, {".vy"}, "", "indent", true, full(false)),
        L("cairo", "Cairo", {"blockchain"}, {".cairo"}, "", "generic", true, full(false)),
        L("motoko", "Motoko", {"blockchain"}, {".mo"}, "", "c-like", true, full(false)),
        L("pact", "Pact", {"blockchain"}, {".pact"}, "", "lisp", true, full(false)),
        L("clarity", "Clarity", {"blockchain"}, {".clar"}, "", "lisp", true, full(false)),
        L("move", "Move", {"blockchain"}, {".move"}, "", "c-like", true, full(false)),
        L("cadence", "Cadence", {"blockchain"}, {".cdc"}, "", "c-like", true, full(false)),
        L("plutus", "Plutus", {"blockchain"}, {".plutus"}, "", "functional", true, full(false)),
        L("verilog", "Verilog", {"hdl-gpu-shader"}, {".v"}, "", "hdl", false, detect_only(kHdl)),
        L("vhdl", "VHDL", {"hdl-gpu-shader"}, {".vhd", ".vhdl"}, "", "hdl", false, detect_only(kHdl)),
        L("glsl", "GLSL", {"hdl-gpu-shader"}, {".glsl", ".vert", ".frag"}, "", "c-like", false, detect_only(kHdl)),
        L("hlsl", "HLSL", {"hdl-gpu-shader"}, {".hlsl"}, "", "c-like", false, detect_only(kHdl)),
        L("wgsl", "WGSL", {"hdl-gpu-shader"}, {".wgsl"}, "", "c-like", false, detect_only(kHdl)),
        L("opencl", "OpenCL", {"hdl-gpu-shader"}, {".cl"}, "", "c-like", false, detect_only(kHdl)),
        L("cuda", "CUDA", {"hdl-gpu-shader"}, {".cu"}, "", "c-like", false, detect_only(kHdl)),
        L("systemverilog", "SystemVerilog", {"hdl-gpu-shader"}, {".sv"}, "", "hdl", false, detect_only(kHdl)),
        L("chapel", "Chapel", {"concurrent"}, {".chpl"}, "", "generic", true, full(false)),
        L("ballerina", "Ballerina", {"concurrent"}, {".bal"}, "", "c-like", true, full(false)),
        L("prolog", "Prolog", {"logic"}, {".pro", ".prolog"}, "", "logic", true, full(false)),
        L("mercury", "Mercury", {"logic"}, {".m"}, "", "logic", true, full(false)),
        L("curry", "Curry", {"logic", "functional"}, {".curry"}, "", "functional", true, full(false)),
        L("oz", "Oz", {"logic"}, {".oz"}, "", "generic", true, full(false)),
        L("chr", "Constraint Handling Rules", {"logic"}, {".chr"}, "", "logic", true, full(false)),
        L("scratch", "Scratch", {"educational-visual"}, {".sb3"}, "", "visual", false, detect_only(kVis)),
        L("blockly", "Blockly", {"educational-visual"}, {".blockly"}, "", "visual", false, detect_only(kVis)),
        L("alice", "Alice", {"educational-visual"}, {".a3p"}, "", "visual", false, detect_only(kVis)),
        L("logo", "Logo", {"educational-visual"}, {".logo", ".lgo"}, "", "script", false, detect_only(kVis)),
        L("appinventor", "App Inventor", {"educational-visual"}, {".aia"}, "", "visual", false, detect_only(kVis)),
        L("kodu", "Kodu", {"educational-visual"}, {".kodu"}, "", "visual", false, detect_only(kVis)),
        L("snap", "Snap!", {"educational-visual"}, {".snap"}, "", "visual", false, detect_only(kVis)),
        L("algol", "ALGOL", {"legacy"}, {".alg", ".algol"}, "", "generic", true, full(false)),
        L("pli", "PL/I", {"legacy"}, {".pli", ".pl1"}, "", "generic", true, full(false)),
        L("apl", "APL", {"legacy"}, {".apl"}, "", "generic", true, full(false)),
        L("simula", "Simula", {"legacy"}, {".sim"}, "", "generic", true, full(false)),
        L("smalltalk", "Smalltalk", {"legacy"}, {".st"}, "", "generic", true, full(false)),
        L("basic", "BASIC", {"legacy"}, {".bas"}, "", "generic", true, full(false)),
        L("brainfuck", "Brainfuck", {"esoteric"}, {".bf"}, "", "esoteric", false, detect_only(kEso)),
        L("befunge", "Befunge", {"esoteric"}, {".befunge"}, "", "esoteric", false, detect_only(kEso)),
        L("intercal", "INTERCAL", {"esoteric"}, {".intercal"}, "", "esoteric", false, detect_only(kEso)),
        L("lolcode", "LOLCODE", {"esoteric"}, {".lol"}, "", "esoteric", false, detect_only(kEso)),
        L("whitespace", "Whitespace", {"esoteric"}, {".ws"}, "", "esoteric", false, detect_only(kEso)),
        L("malbolge", "Malbolge", {"esoteric"}, {".mal"}, "", "esoteric", false, detect_only(kEso)),
        L("abap", "ABAP", {"enterprise-legacy", "enterprise"}, {".abap"}, "", "generic", true, full(false)),
        L("rpg", "RPG", {"enterprise-legacy"}, {".rpg", ".rpgle"}, "", "generic", true, full(false)),
        L("apex", "Apex", {"enterprise-legacy", "enterprise"}, {".cls", ".trigger"}, "", "c-like", true,
          full(false)),
        L("vb6", "VB6", {"enterprise-legacy", "legacy"}, {".frm", ".vbp"}, "", "generic", true, full(false)),
        L("delphi", "Delphi", {"enterprise-legacy", "legacy"}, {".dpr", ".dfm"}, "", "generic", true, full(false)),
        L("coldfusion", "ColdFusion", {"enterprise-legacy", "web"}, {".cfm", ".cfc"}, "", "markup", true,
          full(false)),
        L("jsp", "JSP", {"enterprise-legacy", "web"}, {".jsp"}, "", "markup", true, full(false)),
        L("jsf", "JSF", {"enterprise-legacy", "web"}, {".xhtml"}, "", "markup", true, full(false)),
        L("coffeescript", "CoffeeScript", {"web"}, {".coffee"}, "", "indent", true, full(false)),
        L("haxe", "Haxe", {"web"}, {".hx"}, "", "c-like", true, full(false)),
        L("lua", "Lua", {"scripting-devops"}, {".lua"}, "", "script", true, full(false)),
        L("crystal", "Crystal", {"systems-embedded"}, {".cr"}, "", "script", true, full(false)),
        L("grails", "Grails", {"jvm", "web"}, {".gsp"}, "", "c-like", true, full(false)),
        L("xml", "XML", {"enterprise"}, {".xml"}, "", "markup", true, full(false)),
        L("xquery", "XQuery", {"database-query"}, {".xq", ".xquery"}, "", "sql", true, full(false, kQ)),
        L("ldif", "LDIF", {"enterprise"}, {".ldif"}, "", "generic", true, full(false)),
        L("batch", "Windows Batch", {"scripting-devops"}, {".bat", ".cmd"}, "", "script", true, full(false)),
        L("javaee", "Java EE", {"enterprise-legacy", "enterprise", "jvm"}, {}, "java", "c-like", true,
          full(true, "Flagship: Java EE/JBoss to Spring Boot 3 + Angular.")),
        L("angularjs", "AngularJS", {"web"}, {}, "", "c-like", true,
          full(true, "Rule-based AngularJS to Angular standalone stubs.")),
    };
    return langs;
}

const LanguageSpec* find_language(const std::string& id) {
    auto key = to_lower(id);
    for (const auto& lang : all_languages()) {
        if (lang.id == key) return &lang;
        for (const auto& a : lang.aliases) {
            if (a == key) return &lang;
        }
    }
    return nullptr;
}

int language_count() { return static_cast<int>(all_languages().size()); }

std::vector<std::string> categories() {
    return {"web", "data-ai-ml", "systems-embedded", "mobile", "enterprise", "scripting-devops",
            "database-query", "functional", "jvm", "blockchain", "hdl-gpu-shader", "concurrent",
            "logic", "educational-visual", "legacy", "esoteric", "enterprise-legacy"};
}

}  // namespace forge
