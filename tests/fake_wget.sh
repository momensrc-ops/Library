#!/bin/sh
# fake wget: serves fixtures instead of the network.  usage like wget -O out url
out=""; url=""
while [ $# -gt 0 ]; do
  case "$1" in
    -O) out="$2"; shift 2;;
    -T|-U|--header) shift 2;;
    -q|--no-check-certificate) shift;;
    *) url="$1"; shift;;
  esac
done
echo "$url" >> "${FAKE_LOG:-/dev/null}"
case "$url" in
  *open.php*) printf '<html><a href="downloadurl.php?id=1&type=pdf">PDF</a><a href="downloadurl.php?id=1&amp;type=doc">DOC</a></html>' > "$out";;
  *type=pdf*) printf '%%PDF-1.4 fake pdf body' > "$out";;
  *type=doc*) printf '<html>error page</html>' > "$out";;
  *bookdetails*) printf '<html><a href="../updatecounter.php?action=download&id=9">x</a></html>' > "$out";;
  *updatecounter*) printf 'PK\003\004 zip data application/epub+zip' > "$out";;
  *) exit 1;;
esac
