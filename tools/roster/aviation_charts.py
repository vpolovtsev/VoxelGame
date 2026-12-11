"""Optional regeneration of the retained paint parameterizations, in an xatlas-enabled interpreter.
Input NPZ is emitted by aviation_skin.py --chart-input. Geometry is never generated, moved or simplified.
"""
import argparse
import hashlib
import numpy as np
import xatlas


def unwrap(src,dst):
    data=np.load(src);n=int(data['count']);atlas=xatlas.Atlas()
    for i in range(n):atlas.add_mesh(data[f'p{i}'],data[f't{i}'],data[f'n{i}'])
    pack=xatlas.PackOptions();pack.resolution=1024;pack.padding=5;pack.bilinear=True;pack.rotate_charts=True
    chart=xatlas.ChartOptions();chart.max_iterations=2;atlas.generate(chart,pack)
    result={'mesh_digest':data['mesh_digest'],'count':n};
    for i in range(n):
        remap,faces,uv=atlas[i]; assert np.array_equal(remap[faces],data[f't{i}']), 'unexpected face order from UV packer'
        result[f'v{i}']=remap.astype('u2');result[f't{i}']=faces.astype('u2');result[f'u{i}']=uv.astype('<f4')
    np.savez_compressed(dst,**result);print(dst,atlas.chart_count,'charts',atlas.width,atlas.height)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('input');p.add_argument('output');a=p.parse_args();unwrap(a.input,a.output)
