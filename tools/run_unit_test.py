#!/usr/bin/env python3
import os
import sys
import argparse
import subprocess
from pathlib import Path

def get_all_subdirs(base_path):
    """Recursively finds all subdirectories in a given path."""
    return [str(p) for p in base_path.rglob('*') if p.is_dir()]

def run_unit_test(module_name, top_file_rel_path, cpp_tb_filename):
    # 1. Resolve the absolute path to the repository root
    repo_root = Path(__file__).resolve().parents[1]
    
    # 2. Locate the files based on standard Tiny Vedas directory structure
    top_file = repo_root / top_file_rel_path
    cpp_tb = repo_root / "dv" / "verilator" / cpp_tb_filename
    
    # Sanity checks
    if not top_file.exists():
        print(f"Error: RTL file not found at {top_file}")
        sys.exit(1)
    if not cpp_tb.exists():
        print(f"Error: C++ Testbench not found at {cpp_tb}")
        sys.exit(1)

    # 3. Define global include directories for headers (`include "global.svh"`)
    include_dirs = [
        repo_root / "rtl" / "include",
    ]
    
    # 4. AGGRESSIVE SEARCH: Automatically find every single sub-folder in SVLib and rtl
    search_paths = [top_file.parent] \
                 + get_all_subdirs(repo_root / "SVLib" / "src") \
                 + get_all_subdirs(repo_root / "rtl")
    
    # 5. Explicitly include files with nested/multiple module definitions
    extra_sources = [
        str(repo_root / "SVLib" / "src" / "arith" / "kogge_stone_adder.sv")
    ]
    
    inc_flags = [f"-I{d}" for d in include_dirs]
    search_flags = [f"-y {p}" for p in search_paths]
    
    # 6. Set up an isolated workspace directory under work/
    work_dir = repo_root / "work" / f"unit_{module_name}"
    os.makedirs(work_dir, exist_ok=True)
    
    # 7. Assemble the Verilator command
    cmd = [
        "verilator",
        "--cc",
        "--trace",
        "--build",
        "-j 0",
        "-Wno-MODDUP",       # Ignore duplicate module warnings from SVLib
        "-Wno-DECLFILENAME", # Ignore filename vs module name mismatches
        "-Wno-TIMESCALEMOD", # Ignore missing timescale warnings
        f"--top-module {module_name}",
        f"--Mdir {work_dir / 'obj_dir'}",
        f"--exe {cpp_tb}",
        *inc_flags,
        *search_flags,
        *extra_sources,      # Inject the kogge stone file directly
        str(top_file)
    ]
    
    cmd_str = " ".join(map(str, cmd))
    print(f"Executing Compilation for module '{module_name}':'...")
    
    try:
        # Step A: Compile everything
        subprocess.run(cmd_str, shell=True, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        
        # Step B: Run the generated simulation binary
        exe_path = work_dir / "obj_dir" / f"V{module_name}"
        print(f"\n--- Running Simulation: {module_name} ---")
        
        # Run inside the work directory so waveforms output right there
        result = subprocess.run(str(exe_path), shell=True, cwd=work_dir)
        
        if result.returncode == 0:
            print("\nSimulation Finished Successfully!")
            print(f"Waveform generated at: work/unit_{module_name}/waveform.vcd")
        else:
            print(f"\nSimulation failed with exit code {result.returncode}")
            
    except subprocess.CalledProcessError:
        print(f"\nCompilation Failed! Check the Verilator logs above.")
        sys.exit(1)

if __name__ == "__main__":
    # =================================================================
    # DEFAULT CONFIGURATION
    # =================================================================
    DEFAULT_MODULE = "exu_mac_wrapper"
    DEFAULT_RTL_PATH = "rtl/exu/exu_mac_wrapper.sv"
    DEFAULT_CPP_TB = "exu_mac_tb.cpp"

    # Set up command-line argument parsing
    parser = argparse.ArgumentParser(description="Run standalone Verilator unit tests.")
    
    parser.add_argument(
        "-m", "--module", 
        default=DEFAULT_MODULE,
        help=f"Name of the top-level SystemVerilog module (default: {DEFAULT_MODULE})"
    )
    parser.add_argument(
        "-r", "--rtl-path", 
        default=DEFAULT_RTL_PATH,
        help=f"Relative path to the RTL file from repository root (default: {DEFAULT_RTL_PATH})"
    )
    parser.add_argument(
        "-c", "--cpp-tb", 
        default=DEFAULT_CPP_TB,
        help=f"Name of the C++ testbench wrapper in dv/verilator/ (default: {DEFAULT_CPP_TB})"
    )

    args = parser.parse_args()

    # Launch unit test
    run_unit_test(args.module, args.rtl_path, args.cpp_tb)