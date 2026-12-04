import os
from glob import glob
from setuptools import setup


def collect_data_files(src_dir, dest_dir):
    """Recursively collect all files in src_dir and map to dest_dir."""
    result = []
    for dirpath, _, filenames in os.walk(src_dir):
        if not filenames:
            continue
        rel = os.path.relpath(dirpath, src_dir)
        dest = dest_dir if rel == '.' else os.path.join(dest_dir, rel)
        files = [os.path.join(dirpath, f) for f in filenames]
        result.append((dest, files))
    return result


setup(
    name='xarm_ik',
    version='0.1.0',
    packages=['xarm_ik'],
    data_files=[
        ('share/ament_index/resource_index/packages', ['resource/xarm_ik']),
        ('share/xarm_ik', ['package.xml']),
        *collect_data_files('models', 'share/xarm_ik/models'),
    ],
    install_requires=['setuptools'],
    zip_safe=True,
    author='vlai',
    description='MuJoCo + mink based bimanual IK solver for xarm7',
    license='MIT',
    entry_points={
        'console_scripts': [],
    },
)
