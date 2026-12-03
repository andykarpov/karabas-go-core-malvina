-- Ф0: TG68K kernel on a memory with WAIT clocks per 16-bit access (SRAM = 2), registers-only
-- steps run every clock. Prints the clocks between MARK writes. Generics as src/fit/tg68_fit.vhd.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use std.textio.all;

entity tb_cpu is
	generic(WAIT_CLK : integer := 2; CPU_T : integer := 0; HEXFILE : string := "bench.hex");
end tb_cpu;

architecture sim of tb_cpu is
	type mem_t is array(0 to 65535) of std_logic_vector(15 downto 0);
	impure function load return mem_t is
		file f : text open read_mode is HEXFILE;
		variable l : line; variable m : mem_t := (others => (others => '0'));
		variable i : integer := 0; variable v : std_logic_vector(15 downto 0);
	begin
		while not endfile(f) loop readline(f, l); hread(l, v); m(i) := v; i := i + 1; end loop;
		return m;
	end function;
	signal mem : mem_t := load;
	signal clk : std_logic := '0';
	signal nreset : std_logic := '0';
	signal ce : std_logic;
	signal di, dw : std_logic_vector(15 downto 0);
	signal a : std_logic_vector(31 downto 0);
	signal wr, uds, lds, skip : std_logic;
	signal bs : std_logic_vector(1 downto 0);
	signal cnt : integer := 0;
	signal clocks : integer := 0;
	signal done : boolean := false;
	function cpu_v(t : integer) return std_logic_vector is
	begin
		if t = 3 then return "11"; else return "00"; end if;
	end function;
	function g(t, v20, v00 : integer) return integer is
	begin
		if t = 3 then return v20; else return v00; end if;
	end function;
begin
	clk <= not clk after 5 ns when not done;
	nreset <= '1' after 100 ns;

	cpu : entity work.TG68KdotC_Kernel
		generic map(SR_Read => g(CPU_T,1,0), VBR_Stackframe => g(CPU_T,1,0), extAddr_Mode => g(CPU_T,1,0),
			MUL_Mode => g(CPU_T,1,0), DIV_Mode => g(CPU_T,1,0), BitField => g(CPU_T,1,0),
			BarrelShifter => g(CPU_T,1,0), MUL_Hardware => 1)
		port map(clk => clk, nReset => nreset, clkena_in => ce, data_in => di, IPL => "111",
			IPL_autovector => '1', berr => '0', CPU => cpu_v(CPU_T),
			addr_out => a, data_write => dw, nWr => wr, nUDS => uds, nLDS => lds, busstate => bs,
			longword => open, nResetOut => open, FC => open, clr_berr => open,
			skipFetch => skip, regin_out => open, CACR_out => open, VBR_out => open);

	-- memory access ends with ce = 1 after WAIT_CLK clocks; no access (01) = every clock
	ce <= '1' when bs = "01" or skip = '1' or cnt = WAIT_CLK - 1 else '0';
	di <= mem(to_integer(unsigned(a(16 downto 1))));

	process(clk)
		variable l : line;
		variable io : boolean;
	begin
		if rising_edge(clk) then
			clocks <= clocks + 1;
			if nreset = '0' then
				cnt <= 0;
			elsif bs /= "01" and skip = '0' then
				if cnt = WAIT_CLK - 1 then cnt <= 0; else cnt <= cnt + 1; end if;
			end if;
			io := a(23 downto 16) = x"FF";
			if ce = '1' and bs = "11" and nreset = '1' then
				if io then
					if a(1 downto 0) = "10" then      -- low word of MARK (0) / DONE (4) long
						write(l, string'("MARK ")); write(l, a(2)); write(l, string'(" ")); write(l, to_integer(unsigned(dw)));
						write(l, string'(" at clock ")); write(l, clocks); writeline(output, l);
						if a(2) = '1' then done <= true; end if;
					end if;
				else
					if uds = '0' then mem(to_integer(unsigned(a(16 downto 1))))(15 downto 8) <= dw(15 downto 8); end if;
					if lds = '0' then mem(to_integer(unsigned(a(16 downto 1))))(7 downto 0) <= dw(7 downto 0); end if;
				end if;
			end if;
			if clocks > 100000 then report "timeout" severity failure; end if;
		end if;
	end process;
end sim;
