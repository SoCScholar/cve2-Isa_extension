scripts/
  fpga_vivado.tcl        Vivado batch flow (synth+impl+reports), see header for usage
  fpga_yosys.sh          open-source area estimate (Yosys + slang, xc7 mapping)
  isqrt_unit_yosys.sh    same for the isqrt unit alone
  make_baseline.sh       builds build/baseline = original core (reverse of isqrt_rtl.patch)
  isqrt_rtl.patch        all RTL changes vs. upstream openhwfoundation/cve2 (48e6c27)
  run_unit_tb.sh         exhaustive stand-alone test of cve2_isqrt (unit_tb/)
  plot_waves.py          draws the waveform figure of the report from build/hw_isqrt.vcd
