# usage: PY=/path/to/python-with-build123d-gmsh-numpy sh run2.sh "NAME VAR=.. VAR=.." ...   (parallel; case settings are in ../case/cfg36)
for a in "$@"; do set -- $a; n=$1; shift; mkdir -p $n; ( cd $n; env EM=6000 "$@" ${PY:-python3} ../fea2.py ../../case/v11.py w ${MESH:-1.6}:${KB:-3.0} > log 2>&1; echo "exit $?" >> log ) & done; wait
