"""What the Guess is made of: its skin, nails, teeth, brass, cord and hair as Blender materials (body.py bakes them, show_guess.py shows them)."""
import bpy


class N:
    """Shader nodes by hand."""
    def __init__(self, name):
        self.m = bpy.data.materials.new(name)
        self.m.use_nodes = True
        self.t = self.m.node_tree
        self.p = next(n for n in self.t.nodes if n.type == "BSDF_PRINCIPLED")
        self.at = self.new("ShaderNodeNewGeometry").outputs["Position"]

    def new(self, kind, **v):
        n = self.t.nodes.new(kind)
        for k, x in v.items():
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, n.inputs[k])
            else:
                n.inputs[k].default_value = x
        return n

    def attr(self, k):
        n = self.t.nodes.new("ShaderNodeAttribute")
        n.attribute_name = k
        return n.outputs["Fac"]

    def math(self, what, a, b=0.0, c=0.0):
        n = self.t.nodes.new("ShaderNodeMath")
        n.operation = what
        for i, x in enumerate((a, b, c)):
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, n.inputs[i])
            else:
                n.inputs[i].default_value = x
        return n.outputs[0]

    def noise(self, scale, detail=4.0, rough=0.6, stretch=None):
        at = self.at
        if stretch:
            n = self.t.nodes.new("ShaderNodeVectorMath")
            n.operation = "MULTIPLY"
            n.inputs[1].default_value = stretch
            self.t.links.new(at, n.inputs[0])
            at = n.outputs[0]
        return self.new("ShaderNodeTexNoise", Vector=at, Scale=scale, Detail=detail, Roughness=rough).outputs[0]

    def cells(self, scale, what="DISTANCE_TO_EDGE"):
        n = self.t.nodes.new("ShaderNodeTexVoronoi")
        n.feature = what
        n.inputs["Scale"].default_value = scale
        self.t.links.new(self.at, n.inputs["Vector"])
        return n.outputs[0]

    def ramp(self, f, *stops):
        n = self.t.nodes.new("ShaderNodeValToRGB")
        self.t.links.new(f, n.inputs[0])
        e = n.color_ramp.elements
        while len(e) < len(stops):
            e.new(0.5)
        for q, (at, c) in zip(e, stops):
            q.position, q.color = at, (*c, 1) if isinstance(c, tuple) else (c, c, c, 1)
        return n.outputs[0]

    def mix(self, f, a, b, how="MIX"):
        n = self.t.nodes.new("ShaderNodeMix")
        n.data_type, n.blend_type = "RGBA", how
        for i, x in ((0, f), (6, a), (7, b)):
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, n.inputs[i])
            else:
                n.inputs[i].default_value = (*x, 1) if isinstance(x, tuple) else x
        return n.outputs[2]

    def bump(self, h, far, strength, normal=None):
        n = self.new("ShaderNodeBump", Height=h, Distance=far, Strength=strength)
        if normal is not None:
            self.t.links.new(normal, n.inputs["Normal"])
        return n.outputs[0]

    def set(self, **v):
        for k, x in v.items():
            k = k.replace("_", " ")
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, self.p.inputs[k])
            else:
                self.p.inputs[k].default_value = x
        return self.m


def skin():
    """It has been told of people's skin too, and used all it heard: three people's colours run into one another."""
    n = N("skin")
    who = n.noise(1.7, 3.0, 0.55)
    base = n.ramp(who, (0.38, (0.17, 0.085, 0.050)), (0.45, (0.34, 0.185, 0.115)), (0.53, (0.50, 0.315, 0.215)), (0.62, (0.56, 0.385, 0.285)))
    blot = n.noise(9, 6, 0.65)
    base = n.mix(n.ramp(blot, (0.46, 0.0), (0.74, 0.55)), base, (0.36, 0.125, 0.085))
    base = n.mix(n.ramp(n.noise(26, 5, 0.7), (0.34, 0.8), (0.56, 0.0)), base, (0.34, 0.24, 0.21), "MULTIPLY")
    base = n.mix(n.ramp(n.noise(5, 5, 0.6), (0.40, 0.75), (0.60, 0.0)), base, (0.52, 0.44, 0.42), "MULTIPLY")
    base = n.mix(n.math("MULTIPLY", n.attr("red"), n.math("ADD", 0.25, n.math("MULTIPLY", blot, 0.75))), base, (0.40, 0.115, 0.075))
    base = n.mix(n.math("MULTIPLY", n.attr("ear"), 0.22), base, (0.50, 0.175, 0.12))
    base = n.mix(n.ramp(n.cells(210, "F1"), (0.0, 0.42), (0.22, 0.0)), base, (0.17, 0.075, 0.05))                    # freckles and pores
    base = n.mix(n.ramp(n.attr("lips"), (0.35, 0.0), (0.85, 0.85)), base, (0.33, 0.075, 0.062))
    base = n.mix(n.ramp(n.attr("mouth"), (0.25, 0.0), (0.75, 1.0)), base, (0.115, 0.012, 0.010))
    base = n.mix(n.ramp(n.attr("tongue"), (0.45, 0.0), (0.72, 1.0)), base, n.ramp(n.noise(130, 3), (0.40, (0.40, 0.105, 0.10)), (0.62, (0.58, 0.24, 0.215))))
    dirt = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]
    dirt = n.math("SUBTRACT", n.math("ADD", 0.50, n.math("MULTIPLY", n.noise(14, 6), 0.55)), n.math("MULTIPLY", dirt, 3.2))
    base = n.mix(n.ramp(dirt, (0.15, 0.0), (0.65, 0.88)), base, (0.105, 0.070, 0.045))                               # it walks on its fingertips
    fine = n.bump(n.cells(340), 0.0009, 0.55)
    fine = n.bump(n.noise(75, 5, 0.65, (1, 1, 2.2)), 0.0045, 0.60, fine)
    fine = n.bump(n.cells(95), 0.0011, 0.38, fine)
    fine = n.bump(n.noise(22, 4), 0.014, 0.42, fine)
    wet = n.ramp(n.attr("wet"), (0.25, 0.0), (0.85, 1.0))
    rough = n.math("SUBTRACT", n.math("ADD", 0.46, n.math("MULTIPLY", n.noise(60, 4), 0.20)), n.math("MULTIPLY", wet, 0.42))
    n.p.subsurface_method = "RANDOM_WALK"
    return n.set(Base_Color=base, Roughness=rough, Normal=fine, Subsurface_Weight=0.4, Subsurface_Radius=(1.0, 0.32, 0.17), Subsurface_Scale=0.010, Coat_Weight=n.math("MULTIPLY", wet, 0.8), Coat_Roughness=0.08)


def hard(name):
    n = N(name)
    if name == "nail":
        return n.set(Base_Color=n.ramp(n.noise(60, 5, 0.6, (1, 1, 0.2)), (0.35, (0.33, 0.20, 0.12)), (0.65, (0.62, 0.44, 0.30))), Roughness=0.28, Normal=n.bump(n.noise(190, 2, 0.5, (1, 1, 0.15)), 0.0006, 0.5), Subsurface_Weight=0.3, Subsurface_Scale=0.004)
    if name == "tooth":
        return n.set(Base_Color=n.ramp(n.noise(70, 5, 0.6), (0.33, (0.36, 0.22, 0.095)), (0.62, (0.78, 0.67, 0.47))), Roughness=0.16, Normal=n.bump(n.noise(260, 3), 0.0005, 0.35), Subsurface_Weight=0.35, Subsurface_Scale=0.004, Coat_Weight=0.7)
    if name == "brass":
        old = n.ramp(n.noise(46, 6, 0.7), (0.40, 0.0), (0.58, 1.0))
        return n.set(Base_Color=n.mix(old, (0.085, 0.052, 0.022), (0.62, 0.40, 0.15)), Metallic=1.0, Roughness=n.math("SUBTRACT", 0.50, n.math("MULTIPLY", old, 0.24)), Normal=n.bump(n.noise(160, 4), 0.0006, 0.4))
    if name == "hair":
        return n.set(Base_Color=n.ramp(n.noise(30), (0.4, (0.020, 0.013, 0.010)), (0.6, (0.16, 0.13, 0.11))), Roughness=0.45)
    wave = n.t.nodes.new("ShaderNodeTexWave")
    wave.inputs["Scale"].default_value = 90
    n.t.links.new(n.at, wave.inputs["Vector"])
    return n.set(Base_Color=n.mix(wave.outputs[1], (0.09, 0.05, 0.03), (0.30, 0.21, 0.12)), Roughness=0.9, Normal=n.bump(wave.outputs[1], 0.0012, 0.8))
