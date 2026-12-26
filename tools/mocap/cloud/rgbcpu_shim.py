"""Cloud CPU shim: RGBMoCap/FlowHMR query CUDA memory; answer as if a big idle GPU, while all tensors stay on CPU."""
import os
if os.environ.get('RGB_CPU_SHIM') == '1' and os.name != 'nt':
    import subprocess as _sp
    _orig_init = _sp.Popen.__init__
    def _init(self, *a, **k):
        k.pop('creationflags', None); k.pop('startupinfo', None)
        return _orig_init(self, *a, **k)
    _sp.Popen.__init__ = _init
if os.environ.get('RGB_CPU_SHIM') == '1':
    import torch, types
    c = torch.cuda
    c.is_available = lambda: True
    c.mem_get_info = lambda *a, **k: (14 * 2**30, 16 * 2**30)
    for n in ('memory_allocated', 'memory_reserved', 'max_memory_allocated', 'max_memory_reserved'):
        setattr(c, n, lambda *a, **k: 0)
    for n in ('empty_cache', 'synchronize', 'reset_peak_memory_stats', 'set_per_process_memory_fraction', 'ipc_collect', 'init'):
        setattr(c, n, lambda *a, **k: None)
    c.get_per_process_memory_fraction = lambda *a, **k: 1.0
    c.is_initialized = lambda: False
    c.device_count = lambda: 1
    c.current_device = lambda: 0
    c.get_device_name = lambda *a, **k: 'CPU (cloud shim)'
    c.get_device_capability = lambda *a, **k: (8, 0)
    c.get_device_properties = lambda *a, **k: types.SimpleNamespace(total_memory=16 * 2**30, name='CPU', major=8, minor=0, multi_processor_count=4)
    torch.set_num_threads(int(os.environ.get('RGB_CPU_THREADS', '4')))

if os.environ.get('RGB_CPU_SHIM') == '1':
    import functools
    _cpu = torch.device('cpu')

    def _m(d):
        if isinstance(d, str) and d.startswith('cuda'): return 'cpu'
        if isinstance(d, torch.device) and d.type == 'cuda': return _cpu
        if isinstance(d, int) and not isinstance(d, bool): return 'cpu'
        return d

    def _wrap_dev(fn):
        @functools.wraps(fn)
        def w(*a, **k):
            if 'device' in k: k['device'] = _m(k['device'])
            return fn(*a, **k)
        return w

    for n in ('zeros', 'ones', 'empty', 'full', 'tensor', 'as_tensor', 'arange', 'linspace', 'logspace', 'eye', 'rand',
              'randn', 'randint', 'randperm', 'zeros_like', 'ones_like', 'empty_like', 'full_like', 'rand_like',
              'randn_like', 'from_numpy', 'empty_strided', 'normal', 'tril_indices', 'triu_indices', 'scalar_tensor'):
        if hasattr(torch, n): setattr(torch, n, _wrap_dev(getattr(torch, n)))

    _tto = torch.Tensor.to
    def _to(self, *a, **k):
        a = tuple(_m(x) if isinstance(x, (str, torch.device)) or (i == 0 and isinstance(x, int) and not isinstance(x, bool)) else x for i, x in enumerate(a))
        if 'device' in k: k['device'] = _m(k['device'])
        k.pop('non_blocking', None) if False else None
        return _tto(self, *a, **k)
    torch.Tensor.to = _to
    torch.Tensor.cuda = lambda self, *a, **k: self
    torch.Tensor.pin_memory = lambda self, *a, **k: self
    torch.Tensor.is_pinned = lambda self, *a, **k: False
    _mto = torch.nn.Module.to
    def _mto2(self, *a, **k):
        a = tuple(_m(x) if isinstance(x, (str, torch.device)) or (i == 0 and isinstance(x, int) and not isinstance(x, bool)) else x for i, x in enumerate(a))
        if 'device' in k: k['device'] = _m(k['device'])
        return _mto(self, *a, **k)
    torch.nn.Module.to = _mto2
    torch.nn.Module.cuda = lambda self, *a, **k: self
    c.set_device = lambda *a, **k: None
    c.Stream = lambda *a, **k: types.SimpleNamespace(synchronize=lambda: None, wait_stream=lambda *x: None)
    c.current_stream = lambda *a, **k: types.SimpleNamespace(synchronize=lambda: None, wait_stream=lambda *x: None)
    import contextlib
    c.stream = lambda *a, **k: contextlib.nullcontext()
    c.manual_seed = lambda *a, **k: None
    c.manual_seed_all = lambda *a, **k: None
    _load = torch.load
    def _load2(*a, **k):
        k['map_location'] = 'cpu'
        return _load(*a, **k)
    torch.load = _load2
    _ac = torch.autocast
    class _Autocast(_ac):
        def __init__(self, device_type='cpu', *a, **k):
            device_type = 'cpu' if str(device_type).startswith('cuda') else device_type
            if device_type == 'cpu' and k.get('dtype') == torch.float16: k['dtype'] = torch.bfloat16
            super().__init__(device_type, *a, **k)
    torch.autocast = _Autocast
    torch.amp.autocast = _Autocast
    class _CudaAmpAutocast(_Autocast):
        def __init__(self, enabled=True, dtype=torch.bfloat16, cache_enabled=True):
            super().__init__('cpu', dtype=torch.bfloat16 if dtype == torch.float16 else dtype, enabled=enabled)
    c.amp.autocast = _CudaAmpAutocast
    _gen = torch.Generator
    torch.Generator = lambda device='cpu', *a, **k: _gen(_m(device), *a, **k)
    _jload = torch.jit.load
    def _jload2(f, map_location=None, *a, **k):
        return _jload(f, 'cpu', *a, **k)
    torch.jit.load = _jload2
    _jscript = torch.jit.script
    def _jscript2(obj, *a, **k):
        try:
            return _jscript(obj, *a, **k)
        except Exception:
            return obj  # scripting trips over the CPU shim's wrapped factories; eager is the same maths
    torch.jit.script = _jscript2
