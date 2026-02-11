// SPI-controlled RGB LED (browser writes go to SPI regs)

`default_nettype none

module top(
	output RGB0,
	output RGB1,
	output RGB2,
	input  SPI_SCLK,
	input  SPI_MOSI,
	input  SPI_CSL,
	output SPI_MISO
);
	// Internal low-frequency oscillator
	wire CLKLF;
	SB_LFOSC OSCInst1 (
		.CLKLFEN(1'b1),
		.CLKLFPU(1'b1),
		.CLKLF(CLKLF)
	);

	// SPI slave interface (addr[6:0], 32-bit data)
	wire        spi_we;
	wire        spi_re;
	wire [31:0] spi_wdat;
	wire [6:0]  spi_addr;
	reg  [31:0] spi_rdat;

	spi_slave #(
		.asz(7),
		.dsz(32)
	) u_spi (
		.clk(SPI_SCLK),
		.reset(1'b0),
		.spiclk(SPI_SCLK),
		.spimosi(SPI_MOSI),
		.spimiso(SPI_MISO),
		.spicsl(SPI_CSL),
		.we(spi_we),
		.re(spi_re),
		.wdat(spi_wdat),
		.addr(spi_addr),
		.rdat(spi_rdat)
	);

	localparam REG_R = 7'd0;
	localparam REG_G = 7'd1;
	localparam REG_B = 7'd2;
	localparam REG_ID = 7'd127;

	reg [7:0] pwm_r_spi = 8'd0;
	reg [7:0] pwm_g_spi = 8'd0;
	reg [7:0] pwm_b_spi = 8'd0;

	always @(negedge SPI_SCLK) begin
		if (spi_we) begin
			case (spi_addr)
				REG_R: pwm_r_spi <= spi_wdat[7:0];
				REG_G: pwm_g_spi <= spi_wdat[7:0];
				REG_B: pwm_b_spi <= spi_wdat[7:0];
				default: begin
				end
			endcase
		end
	end

	always @* begin
		case (spi_addr)
			REG_R: spi_rdat = {24'h0, pwm_r_spi};
			REG_G: spi_rdat = {24'h0, pwm_g_spi};
			REG_B: spi_rdat = {24'h0, pwm_b_spi};
			REG_ID: spi_rdat = 32'h52474231; // "RGB1"
			default: spi_rdat = 32'h0;
		endcase
	end

	// Sync registers into LF clock for PWM
	reg [7:0] pwm_r_sync1 = 8'd0;
	reg [7:0] pwm_g_sync1 = 8'd0;
	reg [7:0] pwm_b_sync1 = 8'd0;
	reg [7:0] pwm_r = 8'd0;
	reg [7:0] pwm_g = 8'd0;
	reg [7:0] pwm_b = 8'd0;
	always @(posedge CLKLF) begin
		pwm_r_sync1 <= pwm_r_spi;
		pwm_g_sync1 <= pwm_g_spi;
		pwm_b_sync1 <= pwm_b_spi;
		pwm_r <= pwm_r_sync1;
		pwm_g <= pwm_g_sync1;
		pwm_b <= pwm_b_sync1;
	end

	// Simple PWM
	reg [7:0] pwm_ctr = 8'd0;
	always @(posedge CLKLF) begin
		pwm_ctr <= pwm_ctr + 8'd1;
	end

	wire pwm_r_on = (pwm_r > pwm_ctr);
	wire pwm_g_on = (pwm_g > pwm_ctr);
	wire pwm_b_on = (pwm_b > pwm_ctr);

	// RGB LED driver
	SB_RGBA_DRV #(
		.CURRENT_MODE("0b1"),
		.RGB0_CURRENT("0b000001"),
		.RGB1_CURRENT("0b000001"),
		.RGB2_CURRENT("0b000001")
	) RGBA_DRIVER (
		.CURREN(1'b1),
		.RGBLEDEN(1'b1),
		.RGB0PWM(pwm_r_on),
		.RGB1PWM(pwm_g_on),
		.RGB2PWM(pwm_b_on),
		.RGB0(RGB0),
		.RGB1(RGB1),
		.RGB2(RGB2)
	);
endmodule

// -----------------------------------------------------------------------------
// SPI slave (40-bit transfer, MSB first)
// -----------------------------------------------------------------------------
module spi_slave(clk, reset,
			spiclk, spimosi, spimiso, spicsl,
			we, re, wdat, addr, rdat);
	parameter asz = 7;
	parameter dsz = 32;

	input clk;
	input reset;
	input spiclk;
	input spimosi;
	output spimiso;
	input spicsl;
	output we;
	output re;
	output [dsz-1:0] wdat;
	output [asz-1:0] addr;
	input [dsz-1:0] rdat;

	reg [5:0]  mosi_cnt;
	reg [dsz-1:0] mosi_shift;
	reg rd;
	reg [asz-1:0] addr;
	reg eoa;
	reg re;
	reg [dsz-1:0] wdat;
	reg eot;
	wire spi_reset = reset | spicsl;
	reg we;

	always @(posedge spiclk or posedge spi_reset)
		if (spi_reset)
		begin
			mosi_cnt <= 'b0;
			mosi_shift <= 32'h0;
			eoa <= 'b0;
			rd <= 'b0;
			eot <= 'b0;
			we <= 1'b0;
		end
		else
		begin
			mosi_cnt <= mosi_cnt + 1;
			mosi_shift <= {mosi_shift[dsz-2:0], spimosi};
			if(mosi_cnt == 0)
				rd <= spimosi;
			if(mosi_cnt == asz)
			begin
				addr <= {mosi_shift[asz-2:0],spimosi};
				eoa <= 1'b1;
			end
			re <= rd & (mosi_cnt == asz);
			if(mosi_cnt == (asz+dsz))
			begin
				wdat <= {mosi_shift[dsz-2:0],spimosi};
				eot <= 1'b1;
				we <= ~rd;
			end
			else
				we <= 1'b0;
		end

	reg [dsz-1:0] miso_shift;
	always @(negedge spiclk or posedge spi_reset)
		if (spi_reset)
		begin
			miso_shift <= 32'h0;
		end
		else
		begin
			if(re)
				miso_shift <= rdat;
			else
				miso_shift <= {miso_shift[dsz-2:0],1'b0};
		end

	assign spimiso = eoa ? miso_shift[dsz-1] : 1'b0;

	// write strobe generated on SPI clock domain
endmodule

`default_nettype wire
