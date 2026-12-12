// FPGA top level for CVE2: core + 8 KiB dual-port block RAM + LED register.
// Target: Zynq-7010 (xc7z010clg400-1, Zybo Z7-10 board), 125 MHz board clock.
//
// Memory map (same idea as the simulation testbench)
//   0x0000_0000 - 0x0000_1FFF   8 KiB RAM, initialised from INIT_FILE (firmware image)
//   0x1000_0000                 write: LED register (low 4 bits drive the LEDs)
//   0x1000_0004                 write: ignored (program "exit")
// The instruction port reads port A of the RAM, the data port uses port B. Both ports answer one
// cycle after the request (same handshake as tb_mem.sv).
//
// The core configuration is the one of the simulation testbench (tb_top.sv):
//   MHPMCounterNum = 0, MHPMCounterWidth = 40, RV32E = 0, RV32M = RV32MFast, XInterface = 0.
// Boot address 0x80 (as in tb_top.sv).
`ifndef SYNTHESIS
`define SYNTHESIS
`endif

module fpga_top #(
  parameter string INIT_FILE = "fpga/demo_hw.hex"
) (
  input  logic       clk_i,      // 125 MHz board clock
  input  logic       btn_rst_i,  // active-high push button -> reset
  output logic [3:0] led_o
);
  import cve2_pkg::*;

  localparam int unsigned WORDS = 2048;       // 8 KiB
  localparam logic [31:0] BOOT_ADDR = 32'h0000_0080;

  // ---- reset synchroniser (async assert, sync release) ----
  logic [2:0] rst_sync_q;
  logic       rst_n;
  always_ff @(posedge clk_i or posedge btn_rst_i) begin
    if (btn_rst_i) rst_sync_q <= 3'b000;
    else           rst_sync_q <= {rst_sync_q[1:0], 1'b1};
  end
  assign rst_n = rst_sync_q[2];

  // ---- core ----
  logic        instr_req, instr_gnt, instr_rvalid, instr_err;
  logic [31:0] instr_addr, instr_rdata;
  logic        data_req, data_gnt, data_rvalid, data_we, data_err;
  logic [3:0]  data_be;
  logic [31:0] data_addr, data_wdata, data_rdata;

  x_issue_resp_t x_issue_resp;
  x_result_t     x_result;
  assign x_issue_resp = '0;
  assign x_result     = '0;

  cve2_top #(
    .MHPMCounterNum   (0),
    .MHPMCounterWidth (40),
    .RV32E            (1'b0),
    .RV32M            (RV32MFast),
    .XInterface       (1'b0)
  ) u_core (
    .clk_i, .rst_ni(rst_n), .test_en_i(1'b0), .ram_cfg_i('0),
    .hart_id_i(32'h0), .boot_addr_i(BOOT_ADDR),
    .instr_req_o(instr_req), .instr_gnt_i(instr_gnt), .instr_rvalid_i(instr_rvalid),
    .instr_addr_o(instr_addr), .instr_rdata_i(instr_rdata), .instr_err_i(instr_err),
    .data_req_o(data_req), .data_gnt_i(data_gnt), .data_rvalid_i(data_rvalid),
    .data_we_o(data_we), .data_be_o(data_be), .data_addr_o(data_addr),
    .data_wdata_o(data_wdata), .data_rdata_i(data_rdata), .data_err_i(data_err),
    .x_issue_valid_o(), .x_issue_ready_i(1'b0), .x_issue_req_o(), .x_issue_resp_i(x_issue_resp),
    .x_register_o(), .x_commit_valid_o(), .x_commit_o(), .x_result_valid_i(1'b0),
    .x_result_ready_o(), .x_result_i(x_result),
    .irq_software_i(1'b0), .irq_timer_i(1'b0), .irq_external_i(1'b0), .irq_fast_i(16'h0),
    .irq_nm_i(1'b0),
    .debug_req_i(1'b0), .debug_halted_o(), .dm_halt_addr_i(32'h0), .dm_exception_addr_i(32'h0),
    .crash_dump_o(),
    .fetch_enable_i(1'b1), .core_sleep_o()
  );

  // ---- dual-port RAM ----
  (* ram_style = "block" *) logic [31:0] mem [WORDS];
  initial $readmemh(INIT_FILE, mem);

  wire instr_in_ram = instr_addr[31:13] == '0;
  wire data_in_ram  = data_addr[31:13]  == '0;
  wire [10:0] iw = instr_addr[12:2];
  wire [10:0] dw = data_addr[12:2];

  assign instr_gnt = instr_req;
  assign data_gnt  = data_req;
  assign data_err  = 1'b0;

  logic        instr_rvalid_q, data_rvalid_q, instr_err_q;
  logic [31:0] instr_rdata_q, data_rdata_q;

  always_ff @(posedge clk_i) begin   // port A: instruction fetch
    instr_rdata_q <= mem[iw];
  end
  always_ff @(posedge clk_i) begin   // port B: data
    if (data_req && data_we && data_in_ram) begin
      for (int b = 0; b < 4; b++) if (data_be[b]) mem[dw][8*b +: 8] <= data_wdata[8*b +: 8];
    end
    data_rdata_q <= mem[dw];
  end
  always_ff @(posedge clk_i or negedge rst_n) begin
    if (!rst_n) begin
      instr_rvalid_q <= 1'b0;
      data_rvalid_q  <= 1'b0;
      instr_err_q    <= 1'b0;
    end else begin
      instr_rvalid_q <= instr_req;
      data_rvalid_q  <= data_req;
      instr_err_q    <= !instr_in_ram;
    end
  end
  assign instr_rvalid = instr_rvalid_q;
  assign instr_rdata  = instr_rdata_q;
  assign instr_err    = instr_err_q;
  assign data_rvalid  = data_rvalid_q;
  assign data_rdata   = data_rdata_q;

  // ---- LED register ----
  logic [3:0] led_q;
  always_ff @(posedge clk_i or negedge rst_n) begin
    if (!rst_n)                                                         led_q <= '0;
    else if (data_req && data_we && data_addr == 32'h1000_0000)         led_q <= data_wdata[3:0];
  end
  assign led_o = led_q;
endmodule
