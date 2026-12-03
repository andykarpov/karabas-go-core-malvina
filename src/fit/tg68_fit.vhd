-- karabas: Ф0 fit wrapper, TG68KdotC_Kernel with a fixed CPU type and registered I/O
library ieee;
use ieee.std_logic_1164.all;

entity tg68_fit is
	generic(
		CPU_T : integer := 3;  -- 0 = 68000, 3 = 68020
		SR_R : integer := 1; VBR_S : integer := 1; EXT_A : integer := 1;
		MUL_M : integer := 1; DIV_M : integer := 1; BF : integer := 1; BARREL : integer := 1
	);
	port(clk : in std_logic; nReset : in std_logic; clkena : in std_logic;
		data_in : in std_logic_vector(15 downto 0); IPL : in std_logic_vector(2 downto 0);
		addr_out : out std_logic_vector(31 downto 0); data_write : out std_logic_vector(15 downto 0);
		nWr, nUDS, nLDS : out std_logic; busstate : out std_logic_vector(1 downto 0));
end tg68_fit;

architecture rtl of tg68_fit is
	signal di : std_logic_vector(15 downto 0);
	signal ipl_r : std_logic_vector(2 downto 0);
	signal ce, rst : std_logic;
	signal a : std_logic_vector(31 downto 0);
	signal dw : std_logic_vector(15 downto 0);
	signal wr, uds, lds : std_logic;
	signal bs : std_logic_vector(1 downto 0);
	function cpu_v(t : integer) return std_logic_vector is
	begin
		if t = 3 then return "11"; elsif t = 1 then return "01"; else return "00"; end if;
	end function;
begin
	process(clk) begin
		if rising_edge(clk) then
			di <= data_in; ipl_r <= IPL; ce <= clkena; rst <= nReset;
			addr_out <= a; data_write <= dw; nWr <= wr; nUDS <= uds; nLDS <= lds; busstate <= bs;
		end if;
	end process;

	cpu : entity work.TG68KdotC_Kernel
		generic map(SR_Read => SR_R, VBR_Stackframe => VBR_S, extAddr_Mode => EXT_A,
			MUL_Mode => MUL_M, DIV_Mode => DIV_M, BitField => BF, BarrelShifter => BARREL, MUL_Hardware => 1)
		port map(clk => clk, nReset => rst, clkena_in => ce, data_in => di, IPL => ipl_r,
			IPL_autovector => '1', berr => '0', CPU => cpu_v(CPU_T),
			addr_out => a, data_write => dw, nWr => wr, nUDS => uds, nLDS => lds, busstate => bs,
			longword => open, nResetOut => open, FC => open, clr_berr => open,
			skipFetch => open, regin_out => open, CACR_out => open, VBR_out => open);
end rtl;
