<?xml version="1.0" encoding="UTF-8"?>
<!--
  gradus-zoom.xsl - the Gradus editor zoom dropdown (specs/ui-zoom/plan.md section 7.1; ruled by the user
  2026-11-29). Identity transform for everything else.

    Control row 1 (the Pattern row, origin "0, 36", size "1100, 32"):
      1. every existing view moves right by 64 (a 56 px dropdown plus the row's 8 px gap);
      2. a "Zoom" label (8, 0, 56 x 12) and the ZoomMenu dropdown (8, 13, 56 x 18) become its first two views,
         styled like the row's other dropdowns. No control-tag, no session-tag, no segment-names (the steps come from
         the code; zoom is no parameter).

  Apply:
    npx xslt3 -xsl:specs/ui-zoom/xslt/gradus-zoom.xsl -s:plugins/gradus/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/gradus/editor.uidesc
-->
<xsl:stylesheet version="3.0"
                xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
                xmlns:xs="http://www.w3.org/2001/XMLSchema"
                exclude-result-prefixes="xs">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:variable name="shift" select="64"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <!-- The Pattern row. -->
  <xsl:template match="template[@name='editor']/view[@origin='0, 36' and @size='1100, 32']">
    <xsl:copy>
      <xsl:apply-templates select="@*"/>
      <xsl:text>&#10;            </xsl:text>
      <xsl:comment> Editor zoom (specs/ui-zoom): first control of the row </xsl:comment>
      <xsl:text>&#10;            </xsl:text>
      <view class="CTextLabel" origin="8, 0" size="56, 12"
            font="~ NormalFontSmaller" font-color="text-secondary"
            text-alignment="center" transparent="true" title="Zoom"/>
      <xsl:text>&#10;            </xsl:text>
      <view custom-view-name="ZoomMenu" class="COptionMenu" origin="8, 13" size="56, 18"
            font="~ NormalFontSmaller" font-color="text-menu"
            back-color="bg-dropdown" frame-color="frame-dropdown"
            tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
      <xsl:text>&#10;</xsl:text>
      <xsl:apply-templates select="node()" mode="shift"/>
    </xsl:copy>
  </xsl:template>

  <xsl:template match="@*|node()" mode="shift">
    <xsl:copy><xsl:apply-templates select="@*|node()" mode="shift"/></xsl:copy>
  </xsl:template>

  <!-- Only the row's own views move; their origins are relative to the row. -->
  <xsl:template match="view/@origin" mode="shift">
    <xsl:variable name="x" select="xs:double(normalize-space(substring-before(., ',')))"/>
    <xsl:variable name="y" select="normalize-space(substring-after(., ','))"/>
    <xsl:attribute name="origin" select="concat(string($x + $shift), ', ', $y)"/>
  </xsl:template>
</xsl:stylesheet>
