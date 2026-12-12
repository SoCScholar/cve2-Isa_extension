// RTL file list for FPGA synthesis (paths relative to this folder).
// Differences to files.f: no simulation clock-gate model (replaced by fpga/cve2_clock_gate_fpga.sv),
// no tracer / tracing top; plus the FPGA top level. Define SYNTHESIS.
+incdir+cve2/rtl
+incdir+cve2/vendor/lowrisc_ip/ip/prim/rtl
+incdir+cve2/vendor/lowrisc_ip/dv/sv/dv_utils
cve2/rtl/cve2_pkg.sv
cve2/vendor/lowrisc_ip/ip/prim/rtl/prim_ram_1p_pkg.sv
cve2/rtl/cve2_dot4_2c.sv
cve2/rtl/cve2_satclamp.sv
cve2/rtl/cve2_rsqrt_2c.sv
cve2/rtl/cve2_isqrt.sv
cve2/rtl/cve2_alu.sv
cve2/rtl/cve2_compressed_decoder.sv
cve2/rtl/cve2_controller.sv
cve2/rtl/cve2_cs_registers.sv
cve2/rtl/cve2_csr.sv
cve2/rtl/cve2_counter.sv
cve2/rtl/cve2_decoder.sv
cve2/rtl/cve2_ex_block.sv
cve2/rtl/cve2_fetch_fifo.sv
cve2/rtl/cve2_id_stage.sv
cve2/rtl/cve2_if_stage.sv
cve2/rtl/cve2_load_store_unit.sv
cve2/rtl/cve2_multdiv_fast.sv
cve2/rtl/cve2_multdiv_slow.sv
cve2/rtl/cve2_prefetch_buffer.sv
cve2/rtl/cve2_pmp.sv
cve2/rtl/cve2_register_file_ff.sv
cve2/rtl/cve2_wb.sv
cve2/rtl/cve2_core.sv
fpga/cve2_clock_gate_fpga.sv
cve2/rtl/cve2_top.sv
fpga/fpga_top.sv
