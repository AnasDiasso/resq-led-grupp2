# Läses in (.) av testskripten. På macOS ligger OpenSSL i Homebrew och hittas inte av kompilatorn
# automatiskt. Sätter då CPATH/LIBRARY_PATH. På Linux (CI) görs ingenting.
if [ "$(uname)" = "Darwin" ] && command -v brew >/dev/null 2>&1; then
    _ossl=$(brew --prefix openssl@3 2>/dev/null || true)
    if [ -n "$_ossl" ] && [ -d "$_ossl/include" ]; then
        export CPATH="$_ossl/include${CPATH:+:$CPATH}"
        export LIBRARY_PATH="$_ossl/lib${LIBRARY_PATH:+:$LIBRARY_PATH}"
    fi
fi
