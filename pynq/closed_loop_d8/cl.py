"""cl.py - ctypes wrapper around libcl.so for the demo notebook.

Load the D8 overlay BEFORE calling run(backend="hw"); the PL must be
programmed or the register accesses hang.

Skeleton drafted with AI assistance (Claude) - disclose in the report.
"""
import ctypes
import numpy as np

LOG_FIELDS = 5      # we, id, iq, idx, cost
TIMING_FIELDS = 7   # prepare, write, start_done, read, plant, total, param_write
TIMING_NAMES = ["prepare", "write", "start_done", "read", "plant", "total", "param_write"]

_lib = ctypes.CDLL("./libcl.so")
_lib.cl_run.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_uint32,
                        ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_uint32)]
_lib.cl_run.restype = ctypes.c_int
_lib.cl_timer_hz.restype = ctypes.c_double
_lib.cl_ts.restype = ctypes.c_double


def run(backend="hw", n_joints=8, t_sim=0.15, base_addr=0x40000000):
    """Run the closed loop. Returns (t, log, timing_us).

    log[step, joint, :] = we, id, iq, idx, cost   (float32)
    timing_us[step, :]  = TIMING_NAMES            (microseconds)
    """
    ts = _lib.cl_ts()
    n_steps = int(round(t_sim / ts))
    log = np.zeros((n_steps, n_joints, LOG_FIELDS), dtype=np.float32)
    tim = np.zeros((n_steps, TIMING_FIELDS), dtype=np.uint32)
    rc = _lib.cl_run(1 if backend == "hw" else 0, n_joints, n_steps, base_addr,
                     log.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
                     tim.ctypes.data_as(ctypes.POINTER(ctypes.c_uint32)))
    if rc != 0:
        raise RuntimeError(f"cl_run failed with code {rc}")
    t = np.arange(n_steps) * ts
    timing_us = tim.astype(np.float64) * 1e6 / _lib.cl_timer_hz()
    return t, log, timing_us


def bit_exact(log_a, log_b):
    """True if two logs are identical bit for bit; else (step, joint, field) of first diff."""
    a, b = log_a.view(np.uint32), log_b.view(np.uint32)
    if a.shape == b.shape and np.array_equal(a, b):
        return True
    return tuple(np.argwhere(a != b)[0])
