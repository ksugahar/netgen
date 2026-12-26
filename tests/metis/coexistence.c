#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <metis.h>
#include <stdlib.h>

static int read_indices(PyObject *seq, idx_t *indices, Py_ssize_t size)
{
    for (Py_ssize_t i = 0; i < size; ++i) {
        long value = PyLong_AsLong(PyList_GET_ITEM(seq, i));
        if (PyErr_Occurred())
            return 0;
        indices[i] = (idx_t)value;
    }
    return 1;
}

static PyObject *partition(PyObject *self, PyObject *args)
{
    PyObject *offsets, *neighbors;
    int parts;
    if (!PyArg_ParseTuple(args, "O!O!i", &PyList_Type, &offsets,
                         &PyList_Type, &neighbors, &parts))
        return NULL;
    idx_t n = (idx_t)PyList_GET_SIZE(offsets) - 1;
    idx_t edges = (idx_t)PyList_GET_SIZE(neighbors);
    if (n <= 0 || edges <= 0 || parts < 2 || parts > n) {
        PyErr_SetString(PyExc_ValueError, "invalid graph size");
        return NULL;
    }
    idx_t *data = calloc((size_t)n * 4 + edges + 1, sizeof(*data));
    if (!data)
        return PyErr_NoMemory();
    idx_t *xadj = data, *adjncy = xadj + n + 1, *labels = adjncy + edges;
    idx_t *perm = labels + n, *iperm = perm + n;
    PyObject *result = NULL;
    if (!read_indices(offsets, xadj, n + 1) || !read_indices(neighbors, adjncy, edges))
        goto done;
    if (xadj[0] != 0 || xadj[n] != edges)
        goto invalid;
    for (idx_t i = 0; i < n; ++i)
        if (xadj[i] > xadj[i + 1])
            goto invalid;
    for (idx_t i = 0; i < edges; ++i)
        if (adjncy[i] < 0 || adjncy[i] >= n)
            goto invalid;

    idx_t options[METIS_NOPTIONS], objective, ncon = 1, nparts = parts;
    METIS_SetDefaultOptions(options);
    options[METIS_OPTION_CONTIG] = 1;
    options[METIS_OPTION_UFACTOR] = 100;
    if (METIS_PartGraphKway(&n, &ncon, xadj, adjncy, NULL, NULL, NULL,
                            &nparts, NULL, NULL, options, &objective, labels) != METIS_OK ||
        METIS_NodeND(&n, xadj, adjncy, NULL, NULL, perm, iperm) != METIS_OK) {
        PyErr_SetString(PyExc_RuntimeError, "private METIS call failed");
        goto done;
    }
    for (idx_t i = 0; i < n; ++i) {
        if (perm[i] < 0 || perm[i] >= n || iperm[perm[i]] != i) {
            PyErr_SetString(PyExc_RuntimeError, "invalid NodeND permutation");
            goto done;
        }
    }
    result = PyList_New(n);
    if (!result)
        goto done;
    for (idx_t i = 0; i < n; ++i) {
        PyObject *value = PyLong_FromLong(labels[i]);
        if (!value) {
            Py_CLEAR(result);
            goto done;
        }
        PyList_SET_ITEM(result, i, value);
    }
    goto done;

invalid:
    PyErr_SetString(PyExc_ValueError, "invalid graph endpoints");
done:
    free(data);
    return result;
}

static PyMethodDef methods[] = {
    {"partition", partition, METH_VARARGS, "Partition and reorder a mesh dual graph."},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef module = {
    PyModuleDef_HEAD_INIT, "_metis_coexistence", NULL, -1, methods
};

PyMODINIT_FUNC PyInit__metis_coexistence(void)
{
    return PyModule_Create(&module);
}
