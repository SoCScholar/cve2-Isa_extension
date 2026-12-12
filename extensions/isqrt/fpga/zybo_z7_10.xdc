## Constraints for fpga_top on a Zybo Z7-10 (xc7z010clg400-1)
## 125 MHz board clock -> 8.000 ns period. Change the period here to explore other targets.
set_property -dict {PACKAGE_PIN K17 IOSTANDARD LVCMOS33} [get_ports clk_i]
create_clock -name sys_clk -period 8.000 [get_ports clk_i]

## Reset push button BTN0 (asynchronous input, synchronised in fpga_top)
set_property -dict {PACKAGE_PIN K18 IOSTANDARD LVCMOS33} [get_ports btn_rst_i]
set_false_path -from [get_ports btn_rst_i]

## LEDs LD0..LD3
set_property -dict {PACKAGE_PIN M14 IOSTANDARD LVCMOS33} [get_ports {led_o[0]}]
set_property -dict {PACKAGE_PIN M15 IOSTANDARD LVCMOS33} [get_ports {led_o[1]}]
set_property -dict {PACKAGE_PIN G14 IOSTANDARD LVCMOS33} [get_ports {led_o[2]}]
set_property -dict {PACKAGE_PIN D18 IOSTANDARD LVCMOS33} [get_ports {led_o[3]}]
set_false_path -to [get_ports {led_o[*]}]
