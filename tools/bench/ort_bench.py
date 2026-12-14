# Times one 7.8 s Demucs segment with ONNX Runtime on CPU and CoreML.
import sys, time, numpy as np, onnxruntime as ort
L = 343980
x = (np.random.randn(1, 2, L) * 0.1).astype(np.float32)
def run(path, providers, label, threads=0):
    so = ort.SessionOptions()
    if threads: so.intra_op_num_threads = threads
    so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_ALL
    t0 = time.time()
    try:
        s = ort.InferenceSession(path, so, providers=providers)
    except Exception as e:
        print(label, "load failed", e); return
    tl = time.time() - t0
    name = s.get_inputs()[0].name
    times = []
    for i in range(3):
        t = time.time(); s.run(None, {name: x}); times.append(time.time() - t)
    print(f"{label}: load {tl:.1f}s  runs {['%.2f' % v for v in times]}  RTF {min(times)/7.8:.3f}", flush=True)
for path in sys.argv[1:]:
    print("==", path)
    run(path, ["CPUExecutionProvider"], "CPU")
    for units in ["CPUAndGPU", "ALL"]:
        run(path, [("CoreMLExecutionProvider", {"ModelFormat": "MLProgram", "MLComputeUnits": units}), "CPUExecutionProvider"], "CoreML-" + units)
