// SPDX-License-Identifier: Apache-2.0
// Loaded in the plugin's own realm on the first syntax request.
const hl = require("highlight.js/lib/core");
const languages = {
    javascript: require("highlight.js/lib/languages/javascript"),
    typescript: require("highlight.js/lib/languages/typescript"),
    json: require("highlight.js/lib/languages/json"),
    xml: require("highlight.js/lib/languages/xml"),
    css: require("highlight.js/lib/languages/css"),
    python: require("highlight.js/lib/languages/python"),
    rust: require("highlight.js/lib/languages/rust"),
    bash: require("highlight.js/lib/languages/bash"),
    cpp: require("highlight.js/lib/languages/cpp"),
    csharp: require("highlight.js/lib/languages/csharp"),
    java: require("highlight.js/lib/languages/java"),
    go: require("highlight.js/lib/languages/go"),
    sql: require("highlight.js/lib/languages/sql"),
    markdown: require("highlight.js/lib/languages/markdown")
};
const names = new Map();
for (const [id, factory] of Object.entries(languages)) {
    hl.registerLanguage(id, factory);
    names.set(id,id);
    for (const alias of hl.getLanguage(id).aliases ?? []) names.set(alias.toLowerCase(),id);
}
const resolveLang = id => names.get(String(id ?? "").trim().toLowerCase()) ?? null;

// A caller can mount one element per line. Close and reopen spans so a
// string or comment crossing a newline keeps its color on both lines.
function balance(html) {
    const open = [];
    return html.replace(/<span class="[\w -]+">|<\/span>|\n/g, token => {
        if (token === "\n") return "</span>".repeat(open.length) + "\n" + open.join("");
        if (token === "</span>") open.pop();
        else if (open.length < 16) open.push(token);
        else throw RangeError("Too many nested syntax spans");
        return token;
    });
}

// Token defaults are ordinary CSS. Themes can override them via selectors.
const defaultTokens = [
    ".hljs-keyword,.hljs-meta,.hljs-doctag,.hljs-selector-tag{color:#c586c0}",
    ".hljs-string,.hljs-regexp,.hljs-attribute,.hljs-template-tag{color:#ce9178}",
    ".hljs-type,.hljs-built_in,.hljs-literal,.hljs-tag,.hljs-name{color:#569cd6}",
    ".hljs-comment,.hljs-quote{color:#6a9955}",
    ".hljs-number,.hljs-symbol,.hljs-bullet{color:#b5cea8}",
    ".hljs-title,.hljs-section{color:#dcdcaa}",
    ".hljs-title.class_,.hljs-class{color:#4ec9b0}",
    ".hljs-variable,.hljs-property,.hljs-attr,.hljs-params{color:#9cdcfe}"
].join("\n");
let tokenSheet;
function prepareColors() {
    if (!globalThis.document?.head || tokenSheet?.parentNode) return;
    tokenSheet = document.createElement("style");
    tokenSheet.textContent = defaultTokens;
    document.head.prepend(tokenSheet);
}

const grammars = new Map();
function getGrammar(id) {
    const language = resolveLang(id);
    if (!language) return null;
    prepareColors();
    if (!grammars.has(language)) grammars.set(language, Object.freeze({
        highlightToHtml(code) {
            if (typeof code !== "string" || code.length > 16384) throw RangeError("Code block exceeds 16 KiB");
            const result = hl.highlight(code, {language,ignoreIllegals:true});
            if (result.errorRaised) throw result.errorRaised;
            if (result.value.length > 131072) throw RangeError("Highlighted output exceeds 128 KiB");
            return {html:balance(result.value)};
        }
    }));
    return grammars.get(language);
}
module.exports = {resolveLang,getGrammar};
