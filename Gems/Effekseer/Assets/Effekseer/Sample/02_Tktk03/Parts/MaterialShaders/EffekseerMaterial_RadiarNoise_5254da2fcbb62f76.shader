{
    "Source": "EffekseerMaterial_RadiarNoise_5254da2fcbb62f76.azsl",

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
