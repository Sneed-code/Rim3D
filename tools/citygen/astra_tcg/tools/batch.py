# A matrix point cloud avoids 30,000 linked objects and preserves the shear
# of a two-ring rib. Input coordinates are survey metres with scale applied last.
def scatter(name, mesh, placements):
    source = D.objects.new(name + " master", mesh)
    cloud = D.meshes.new(name + " locations")
    cloud.vertices.add(len(placements))
    matrices = np.empty((len(placements), 4, 4), np.float32)
    for index, (x, y, z, yaw, scale, pitch, shear, shift) in enumerate(placements):
        sc = (scale,) * 3 if type(scale) != tuple else scale
        m = Matrix.Diagonal((*sc, 1))
        if shear:
            if name.startswith("TC_Rib"):
                m[0][2], m[1][2] = shear
            else:
                m[2][0] = shear
        mat = Matrix.Rotation(radians(yaw), 4, "Z") @ Matrix.Rotation(radians(pitch), 4, "Y") @ m
        mat.translation = x, y, z
        matrices[index] = mat.transposed()
    cloud.vertices.foreach_set("co", matrices[:, 3, :3].copy().ravel())
    attr = cloud.attributes.new("placement", "FLOAT4X4", "POINT")
    attr.data.foreach_set("value", matrices.ravel())
    cloud.update()
    points = D.objects.new(name + " array", cloud)
    C.link(points)
    tree = D.node_groups.new(name + " scatter", "GeometryNodeTree")
    tree.interface.new_socket(name="Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    tree.interface.new_socket(name="Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
    src = tree.nodes.new("NodeGroupInput")
    sink = tree.nodes.new("NodeGroupOutput")
    model = tree.nodes.new("GeometryNodeObjectInfo")
    value(model, "Object", source)
    spread = tree.nodes.new("GeometryNodeInstanceOnPoints")
    link(tree, src.outputs[0], spread.inputs["Points"])
    link(tree, model.outputs["Geometry"], spread.inputs["Instance"])
    matrix = tree.nodes.new("GeometryNodeInputNamedAttribute")
    matrix.data_type = "FLOAT4X4"
    value(matrix, "Name", "placement")
    apply = tree.nodes.new("GeometryNodeSetInstanceTransform")
    link(tree, spread.outputs[0], apply.inputs[0])
    link(tree, matrix.outputs[0], apply.inputs["Transform"])
    link(tree, apply.outputs[0], sink.inputs[0])
    points.modifiers.new(name="Instances", type="NODES").node_group = tree
