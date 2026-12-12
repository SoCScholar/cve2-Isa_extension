// FPGA replacement for cve2_clock_gate.sv (which is a latch-based simulation model).
// The clock is not gated on the FPGA: the core simply gets the free-running clock. This is
// functionally equivalent (the core is idle while "sleeping"); it only gives up the dynamic power
// saving of gating. A BUFGCE could be used instead if the saving is wanted.
module cve2_clock_gate (
  input  logic clk_i,
  input  logic en_i,
  input  logic scan_cg_en_i,
  output logic clk_o
);
  logic unused_en;
  assign unused_en = en_i | scan_cg_en_i;
  assign clk_o = clk_i;
endmodule
