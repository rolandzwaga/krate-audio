<?xml version="1.0" encoding="UTF-8"?>
<!--
  gradus-footer.xsl - the Gradus footer captions (specs/ui-zoom/plan.md section 10, parked issue; layout ruled by the
  user 2026-11-29). Identity transform for everything else.

    Footer (container origin "0, 778", size "1100, 34"): the "Vol", "Wave" and "Decay" captions were drawn over their
    controls (captions at y 2-12, knobs from y 3, the menu from y 9). Each caption now sits LEFT of its control on the
    control's centre line (y 12-22, right-aligned), and the knobs (28 px) and the menu keep their size:
      Vol   (78, 12, 22 x 10)  -> knob AuditionVolume    (102, 3)
      Wave  (140, 12, 30 x 10) -> menu AuditionWaveform  (172, 8)
      Decay (238, 12, 32 x 10) -> knob AuditionDecay     (272, 3)

  Apply (one run; the first and last elements move, so the output side has its own prefixes):
    npx xslt3 -xsl:specs/ui-zoom/xslt/gradus-footer.xsl -s:plugins/gradus/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/gradus/editor.uidesc
    node specs/ui-zoom/xslt/splice-block.js
         '- -out-first=<view class="CTextLabel" origin="78, 12"' '- -out-last=<view class="ArcKnob" origin="272, 3"'
         <uidesc> <xslt-out> <spliced> '<view class="CTextLabel" origin="78, 2"' '<view class="ArcKnob" origin="186, 3"'
  ("- -" is two hyphens: XML comments cannot hold a double hyphen.)
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <!-- One footer child: replace the named attributes, keep the rest in their order. -->
  <xsl:template name="restyle">
    <xsl:param name="origin"/>
    <xsl:param name="size" select="''"/>
    <xsl:param name="align" select="''"/>
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = 'origin'"><xsl:attribute name="origin" select="$origin"/></xsl:when>
          <xsl:when test="name() = 'size' and $size != ''"><xsl:attribute name="size" select="$size"/></xsl:when>
          <xsl:when test="name() = 'text-alignment' and $align != ''">
            <xsl:attribute name="text-alignment" select="$align"/>
          </xsl:when>
          <xsl:otherwise><xsl:copy/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
      <xsl:apply-templates select="node()"/>
    </xsl:copy>
  </xsl:template>

  <xsl:template match="view[@origin = '0, 778' and @size = '1100, 34']/view[@class = 'CTextLabel' and @title = 'Vol']">
    <xsl:call-template name="restyle">
      <xsl:with-param name="origin" select="'78, 12'"/><xsl:with-param name="size" select="'22, 10'"/>
      <xsl:with-param name="align" select="'right'"/>
    </xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@origin = '0, 778' and @size = '1100, 34']/view[@control-tag = 'AuditionVolume']">
    <xsl:call-template name="restyle"><xsl:with-param name="origin" select="'102, 3'"/></xsl:call-template>
  </xsl:template>

  <xsl:template match="view[@origin = '0, 778' and @size = '1100, 34']/view[@class = 'CTextLabel' and @title = 'Wave']">
    <xsl:call-template name="restyle">
      <xsl:with-param name="origin" select="'140, 12'"/><xsl:with-param name="size" select="'30, 10'"/>
      <xsl:with-param name="align" select="'right'"/>
    </xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@origin = '0, 778' and @size = '1100, 34']/view[@control-tag = 'AuditionWaveform']">
    <xsl:call-template name="restyle"><xsl:with-param name="origin" select="'172, 8'"/></xsl:call-template>
  </xsl:template>

  <xsl:template match="view[@origin = '0, 778' and @size = '1100, 34']/view[@class = 'CTextLabel' and @title = 'Decay']">
    <xsl:call-template name="restyle">
      <xsl:with-param name="origin" select="'238, 12'"/><xsl:with-param name="size" select="'32, 10'"/>
      <xsl:with-param name="align" select="'right'"/>
    </xsl:call-template>
  </xsl:template>
  <xsl:template match="view[@origin = '0, 778' and @size = '1100, 34']/view[@control-tag = 'AuditionDecay']">
    <xsl:call-template name="restyle"><xsl:with-param name="origin" select="'272, 3'"/></xsl:call-template>
  </xsl:template>
</xsl:stylesheet>
