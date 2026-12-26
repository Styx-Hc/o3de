{
    "Source": "EffekseerMaterial_ToonWaterTube_c7f787a1b6eb9718.azsl",

    "DepthStencilState": {
        "Depth": {
            "Enable": true,
            "WriteMask": "All",
            "CompareFunc": "GreaterEqual"
        }
    },

    "RasterState": {
        "CullMode": "None",
        "DepthClipEnable": true
    },

    "GlobalTargetBlendState": {
        "Enable": true,
        "BlendSource": "AlphaSource",
        "BlendDest": "AlphaSourceInverse",
        "BlendOp": "Add"
    },

    "DrawList": "effekseer",

    "ProgramSettings":
    {
        "EntryPoints":
        [
            {
                "name": "MainVS",
                "type": "Vertex"
            },
            {
                "name": "MainPS",
                "type": "Fragment"
            }
        ]
    }
}
