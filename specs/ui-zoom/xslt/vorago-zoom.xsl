<?xml version="1.0" encoding="UTF-8"?>
<!--
  vorago-zoom.xsl - the Vorago editor zoom dropdown (specs/ui-zoom/plan.md section 7.3; ruled by the user
  2026-11-29). Identity transform for everything else.

    Header (uidesc-label "header", 1100 x 36). Every header control is "label + control"; the gap after PRESETS
    (124-214) is only 48 px, so the controls after it make room:
      1. a "Zoom" label (222, 11, 40 x 14) and the ZoomMenu dropdown (266, 9, 56 x 18) follow PRESETS, styled like the
         Voices menu. No control-tag, no session-tag (the steps come from the code; zoom is no parameter);
      2. the rest of the row, by control-tag / title (x, width):
           Gain label 262 -> 336 | Gain slider 302 -> 376, 120 -> 90 | Voices label 440 -> 484 | Voices menu
           488 -> 532 | Seed label 566 -> 610 | Seed menu 604 -> 648, 80 -> 72 ("Seed 16" is ~42 px) |
           Saturation label 702 -> 738, 70 -> 60 ("Saturation" is ~52 px) | Saturation slider 776 -> 802,
           120 -> 90 (ends at 892; Check for Updates starts at 904).

  Apply (one element only; see specs/ui-zoom/plan.md step P.1):
    npx xslt3 -xsl:specs/ui-zoom/xslt/vorago-zoom.xsl -s:plugins/vorago/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/vorago/editor.uidesc
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <!-- A header view moved to x = $x (y kept) and, when $w is given, resized to width $w (height kept). -->
  <xsl:template name="place">
    <xsl:param name="x"/>
    <xsl:param name="w" select="()"/>
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = 'origin'">
            <xsl:attribute name="origin" select="concat($x, ', ', normalize-space(substring-after(., ',')))"/>
          </xsl:when>
          <xsl:when test="name() = 'size' and exists($w)">
            <xsl:attribute name="size" select="concat($w, ', ', normalize-space(substring-after(., ',')))"/>
          </xsl:when>
          <xsl:otherwise><xsl:copy/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
      <xsl:apply-templates select="node()"/>
    </xsl:copy>
  </xsl:template>

  <!-- 1. Zoom label + dropdown right after the preset button. -->
  <xsl:template match="view[@uidesc-label='header']/view[@custom-view-name='PresetBrowserButton']">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
    <xsl:text>&#10;      </xsl:text>
    <xsl:comment> Editor zoom (specs/ui-zoom): after PRESETS </xsl:comment>
    <xsl:text>&#10;      </xsl:text>
    <view class="CTextLabel" title="Zoom" origin="222, 11" size="40, 14" font="label-font" font-color="text-dim"
          transparent="true" text-alignment="right" mouse-enabled="false"/>
    <xsl:text>&#10;      </xsl:text>
    <view custom-view-name="ZoomMenu" class="COptionMenu" origin="266, 9" size="56, 18" font="label-font"
          font-color="text" frame-color="accent" back-color="track" fill-color="track" frame-width="1"
          transparent="false" style-3D-in="false" style-3D-out="false"
          tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
  </xsl:template>

  <!-- 2. The rest of the row. -->
  <xsl:template match="view[@uidesc-label='header']/view[@class='CTextLabel' and @title='Gain']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="336"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@uidesc-label='header']/view[@control-tag='MasterGain']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="376"/><xsl:with-param name="w" select="90"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@uidesc-label='header']/view[@class='CTextLabel' and @title='Voices']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="484"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@uidesc-label='header']/view[@control-tag='Polyphony']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="532"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@uidesc-label='header']/view[@class='CTextLabel' and @title='Seed']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="610"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@uidesc-label='header']/view[@control-tag='Seed']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="648"/><xsl:with-param name="w" select="72"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@uidesc-label='header']/view[@class='CTextLabel' and @title='Saturation']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="738"/><xsl:with-param name="w" select="60"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@uidesc-label='header']/view[@control-tag='OutputSaturation']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="802"/><xsl:with-param name="w" select="90"/></xsl:call-template>
  </xsl:template>
</xsl:stylesheet>
