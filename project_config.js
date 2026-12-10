// V9MEDIR: medidas do V9990 (programa do MSX-DOS 2), compilado com o MSXgl.
if (process.env.MSXGL_ROOT)
    RootDir = `${process.env.MSXGL_ROOT.replace(/\\\\/g, '/')}/`;
ProjName = 'v9medir';
ProjModules = ['source/main'];
LibModules = ['v9990', 'system'];
Machine = '2';
Target = 'DOS2';
DOSParseArg = false;
CompileComplexity = 'Default';
EmulV9990 = true;
Emul60Hz = true;
